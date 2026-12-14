"""Lint and validate the project. Exit code 1 when anything fails.

  python tools/lint.py                    repo checks, clang-format, clang-tidy
  python tools/lint.py --fix              apply clang-format to every C++ file first
  python tools/lint.py --update-baseline  write the current finding counts to tools/lint_baseline.txt (only after fixing
                                          debt: the counts may only go down)
  python tools/lint.py --only checks,format,docs,tidy

  checks  tools/check_repo.py: the mod's include list, CMake source lists, file headers, documentation
          references, text hygiene.
  format  clang-format (.clang-format) on every C++ file in src and tests: any difference fails.
  docs    pymarkdown (.pymarkdown.json) on every Markdown file.
  tidy    clang-tidy (.clang-tidy) on every source file, the launcher in both editions, through the compile commands of a
          Ninja build in build-lint/ (configured on the first run; needs Visual Studio). Findings are counted per file and
          check and compared with tools/lint_baseline.txt.

Tools: python -m pip install -r tools/requirements-lint.txt (or LLVM from winget install LLVM.LLVM).
"""
import argparse
import concurrent.futures
import json
import os
import pathlib
import re
import shutil
import subprocess
import sys

ROOT = pathlib.Path(__file__).resolve().parent.parent
LINT_BUILD = ROOT / "build-lint"
BASELINE = ROOT / "tools/lint_baseline.txt"
LLVM_DIRS = [pathlib.Path(r"C:\Program Files\LLVM\bin")]
CPP_SUFFIXES = {".cpp", ".h", ".inl"}
sys.path.insert(0, str(ROOT / "tools"))
import check_repo  # noqa: E402  (tools/ is not a package)

# GitHub keeps at most 10 error annotations per step; the full list is in the log.
MAX_ANNOTATIONS = 10
problems = []


def problem(msg):
    """Report one lint failure: printed now, and repeated as an annotation at the end in GitHub Actions."""
    print("  " + msg)
    problems.append(msg)


def annotate():
    """In GitHub Actions, repeat the problems as error annotations: they show on the run page and on pull requests, and
    the checks API serves them without the sign-in the logs need."""
    if os.environ.get("GITHUB_ACTIONS") != "true":
        return
    shown = problems[:MAX_ANNOTATIONS]
    if len(problems) > len(shown):
        shown[-1] = f"{len(problems) - len(shown) + 1} more problem(s): see the log of the lint step"
    for msg in shown:
        text = msg.replace("%", "%25").replace("\r", "%0D").replace("\n", "%0A")
        print(f"::error title=lint::{text}")


def fatal(msg):
    problems.append(msg)
    annotate()
    sys.exit(msg)


def tool(name):
    found = shutil.which(name)
    if found:
        return found
    for d in LLVM_DIRS:
        cand = d / f"{name}.exe"
        if cand.exists():
            return str(cand)
    fatal(f"lint: {name} not found: python -m pip install -r tools/requirements-lint.txt")


def cpp_files():
    return [p for p in check_repo.repo_files()
            if p.suffix in CPP_SUFFIXES and check_repo.rel(p).startswith(("src/", "tests/"))]


# ---- baseline: "<count> <check> <path>" per line ----
def read_baseline():
    base = {}
    if BASELINE.exists():
        for line in BASELINE.read_text(encoding="utf-8").splitlines():
            if line.strip() and not line.startswith("#"):
                count, check, path = line.split(maxsplit=2)
                base[(check, path)] = int(count)
    return base


def write_baseline(counts):
    lines = ["# Lint debt: findings the code had when the checks were turned on, per check and file. tools/lint.py fails",
             "# when a count goes up, and when one goes down without this file being updated (--update-baseline), so the",
             "# debt only shrinks. Never add entries by hand."]
    for (check, path), n in sorted(counts.items(), key=lambda kv: (kv[0][1], kv[0][0])):
        lines.append(f"{n} {check} {path}")
    BASELINE.write_text("\n".join(lines) + "\n", encoding="utf-8", newline="\n")


def compare(counts, base, kinds):
    """Compare the current counts of the checks selected by kinds with the baseline."""
    ok = True
    for key in sorted(set(counts) | set(base)):
        if not kinds(key[0]):
            continue
        now, was = counts.get(key, 0), base.get(key, 0)
        if now > was:
            problem(f"{key[1]}: {key[0]}: {now} (baseline {was}): fix the new ones")
            ok = False
        elif now < was:
            problem(f"{key[1]}: {key[0]}: {now} (baseline {was}): debt went down, run python tools/lint.py --update-baseline")
            ok = False
    return ok


# ---- steps ----
def run_checks():
    print("== repo checks")
    ok = check_repo.main() == 0
    problems.extend(check_repo.errors)
    return ok


def run_format(fix):
    print("== clang-format")
    files = [str(p) for p in cpp_files()]
    cf = tool("clang-format")
    if fix:
        subprocess.run([cf, "-i", "--style=file", *files], cwd=ROOT, check=True)
    r = subprocess.run([cf, "--dry-run", "--Werror", "--style=file", *files], cwd=ROOT, capture_output=True, text=True)
    bad = sorted({check_repo.rel(pathlib.Path(m).resolve()) for m in re.findall(r"^(.+?):\d+:\d+: error:", r.stderr, re.M)})
    for b in bad:
        problem(f"{b}: not formatted")
    if bad:
        print("  (python tools/lint.py --fix formats them; editors format on save, see AGENTS.md)")
    else:
        print("formatting ok")
    return not bad


def run_docs():
    print("== pymarkdown")
    docs = [str(p) for p in check_repo.repo_files() if p.suffix == ".md"]
    r = subprocess.run([sys.executable, "-m", "pymarkdown", "--config", ".pymarkdown.json", "scan", *docs], cwd=ROOT,
                       capture_output=True, text=True)
    if "No module named pymarkdown" in r.stderr:
        fatal("lint: pymarkdown not found: python -m pip install -r tools/requirements-lint.txt")
    for line in (r.stdout + r.stderr).splitlines():
        line = line.replace(str(ROOT) + "\\", "").replace(str(ROOT) + "/", "")
        if r.returncode != 0:
            problem(line)
        else:
            print("  " + line)
    print("markdown ok" if r.returncode == 0 else "  (fix the documents; the rules are in .pymarkdown.json)")
    return r.returncode == 0


def vcvars():
    vswhere = (pathlib.Path(os.environ.get("ProgramFiles(x86)", r"C:\Program Files (x86)"))
               / "Microsoft Visual Studio/Installer/vswhere.exe")
    vs = subprocess.check_output([str(vswhere), "-latest", "-products", "*", "-property", "installationPath"],
                                 text=True).strip()
    return pathlib.Path(vs) / "VC/Auxiliary/Build/vcvars64.bat"


def compiled_files(db):
    return {pathlib.Path(e["file"]).resolve() for e in json.loads(db.read_text(encoding="utf-8"))}


def configure_lint_build():
    """Configure build-lint, again whenever a source file is missing from its compile commands: CMake globs tests/*.cpp
    at configure time, so a new file would otherwise never be linted here (CI configures from scratch and would)."""
    db = LINT_BUILD / "compile_commands.json"
    sources = {p.resolve() for p in cpp_files() if p.suffix == ".cpp"}
    if db.exists() and sources <= compiled_files(db):
        return db
    print("configuring build-lint (Ninja, compile commands for clang-tidy)...")
    args = f'-S "{ROOT}" -B "{LINT_BUILD}" -G Ninja -DCMAKE_BUILD_TYPE=Release -DCMAKE_EXPORT_COMPILE_COMMANDS=ON'
    cmd = f"cmake {args}" if shutil.which("cl") else f'call "{vcvars()}" >nul && cmake {args}'
    # One string, not a list: subprocess would escape the inner quotes as \" for the C runtime, which cmd does not
    # understand. /s makes cmd drop only the outer pair of quotes.
    r = subprocess.run(f'cmd /d /s /c "{cmd}"', cwd=ROOT, capture_output=True, text=True)
    if r.returncode != 0 or not db.exists():
        print(r.stdout[-3000:], r.stderr[-3000:])
        fatal("lint: configuring build-lint failed")
    return db


def tidy_units(db):
    units, seen = [], set()
    for e in json.loads(db.read_text(encoding="utf-8")):
        f = pathlib.Path(e["file"]).resolve()
        if f.suffix != ".cpp" or "_deps" in f.parts:
            continue
        extra = ["--extra-arg=/DDT_FLAT=1"] if "DT_FLAT" in e.get("command", " ".join(e.get("arguments", []))) else []
        if (str(f).lower(), tuple(extra)) not in seen:
            seen.add((str(f).lower(), tuple(extra)))
            units.append((f, extra))
    return units


def run_tidy(jobs, base, counts):
    print("== clang-tidy")
    db = configure_lint_build()
    tidy = tool("clang-tidy")
    units = tidy_units(db)

    def one(unit):
        f, extra = unit
        r = subprocess.run([tidy, "-p", str(LINT_BUILD), "--quiet", *extra, str(f)], cwd=ROOT, capture_output=True,
                           text=True, errors="replace")
        return r.stdout + r.stderr

    findings = {}
    with concurrent.futures.ThreadPoolExecutor(jobs) as ex:
        for out in ex.map(one, units):
            for m in re.finditer(r"^(.+?):(\d+):(\d+): (?:warning|error): (.+?) \[([\w\-.,]+)\]$", out, re.M):
                path = pathlib.Path(m.group(1)).resolve()
                if "_deps" in path.parts or ROOT not in path.parents:
                    continue
                for check in m.group(5).split(","):
                    if not check.startswith("-"):
                        findings[(check, check_repo.rel(path), int(m.group(2)), int(m.group(3)))] = m.group(4)
    for (check, path, _, _) in findings:
        counts[(check, path)] = counts.get((check, path), 0) + 1
    ok = compare(counts, base, lambda c: True)
    over = {k for k in counts if counts[k] > base.get(k, 0)}
    for (check, path, line, col), msg in sorted(findings.items(), key=lambda kv: (kv[0][1], kv[0][2])):
        if (check, path) in over:
            problem(f"{path}:{line}:{col}: {msg} [{check}]")
    total = sum(counts.values())
    debt = sum(base.values())
    print(f"{len(units)} files checked, {total} finding(s), baseline {debt}")
    return ok


def main():
    sys.stdout.reconfigure(line_buffering=True)
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--fix", action="store_true", help="format every C++ file with clang-format first")
    ap.add_argument("--update-baseline", action="store_true", help="write the current counts to tools/lint_baseline.txt")
    ap.add_argument("--only", default="checks,format,docs,tidy", help="comma-separated: checks, format, docs, tidy")
    ap.add_argument("--jobs", type=int, default=os.cpu_count() or 4)
    a = ap.parse_args()
    steps = set(a.only.split(","))
    base = read_baseline()
    counts = {}
    ok = True
    if "format" in steps:
        ok &= run_format(a.fix)
    if "docs" in steps:
        ok &= run_docs()
    if "checks" in steps:
        ok &= run_checks()
    if "tidy" in steps:
        ok &= run_tidy(a.jobs, base, counts)
    if a.update_baseline:
        if "tidy" not in steps:
            sys.exit("lint: --update-baseline needs the tidy step")
        grew = [k for k in counts if counts[k] > base.get(k, 0)]
        if BASELINE.exists() and grew:
            sys.exit(f"lint: baseline not updated: {len(grew)} count(s) went up; fix those first")
        write_baseline(counts)
        print(f"baseline written: {sum(counts.values())} findings in {len(counts)} entries")
        return 0
    annotate()
    print("lint: ok" if ok else "lint: FAILED")
    return 0 if ok else 1


if __name__ == "__main__":
    sys.exit(main())
