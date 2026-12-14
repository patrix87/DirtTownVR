"""Repository checks that the compiler and clang-tidy cannot do: file sizes, the mod's include list, the CMake source lists,
file headers and text hygiene. Run from anywhere: python tools/check_repo.py. Exit code 1 when a check fails.
"""
import pathlib
import re
import subprocess
import sys

ROOT = pathlib.Path(__file__).resolve().parent.parent
MAX_LINES = 400  # AGENTS.md: files under about 400 lines
CODE_SUFFIXES = {".cpp", ".h", ".inl"}
SOURCE_SUFFIXES = CODE_SUFFIXES | {".asm"}  # the files of src: headers, source map, CMake lists
TEXT_SUFFIXES = SOURCE_SUFFIXES | {".py", ".yml", ".rc", ".json"}
TEXT_NAMES = {"CMakeLists.txt", ".clang-format", ".clang-tidy", ".gitignore", ".gitattributes", ".editorconfig"}

errors = []


def fail(path, msg):
    errors.append(f"{path}: {msg}")


def repo_files():
    out = subprocess.check_output(["git", "ls-files", "--cached", "--others", "--exclude-standard"], cwd=ROOT, text=True)
    return sorted({ROOT / f for f in out.splitlines() if f and (ROOT / f).is_file()})


def rel(p):
    return p.relative_to(ROOT).as_posix()


def check_text(files):
    """UTF-8, LF line endings, no tabs, no trailing spaces, a final newline (code and config files)."""
    for p in files:
        if p.suffix not in TEXT_SUFFIXES and p.name not in TEXT_NAMES:
            continue
        b = p.read_bytes()
        try:
            b.decode("utf-8")
        except UnicodeDecodeError:
            fail(rel(p), "not UTF-8")
            continue
        if b"\r" in b:
            fail(rel(p), "CRLF line endings (use LF)")
        if b and not b.endswith(b"\n"):
            fail(rel(p), "no newline at the end of the file")
        for i, line in enumerate(b.split(b"\n"), 1):
            if b"\t" in line and p.suffix != ".rc":
                fail(f"{rel(p)}:{i}", "tab character (indent with spaces)")
            if line.rstrip() != line.rstrip(b"\r"):
                fail(f"{rel(p)}:{i}", "trailing whitespace")


def check_sizes(files, sizes):
    """Files over MAX_LINES are recorded as "file-lines" debt in sizes; tools/lint.py compares them with the baseline."""
    for p in files:
        if p.suffix in CODE_SUFFIXES and rel(p).startswith(("src/", "tests/")):
            n = p.read_text(encoding="utf-8").count("\n")
            if n > MAX_LINES:
                sizes[("file-lines", rel(p))] = n


def check_docs(files):
    """Documentation drift: every source file is described in docs/architecture.md, and every repository path the
    documents name in backticks exists."""
    def inline_code(text):
        return re.findall(r"`([^`]+)`", re.sub(r"```.*?```", "", text, flags=re.S))

    arch = (ROOT / "docs/architecture.md").read_text(encoding="utf-8")
    quoted = " ".join(inline_code(arch))
    for p in files:
        r = rel(p)
        if p.suffix not in SOURCE_SUFFIXES or not r.startswith("src/"):
            continue
        stem = p.stem
        if not re.search(rf"(?<![\w]){re.escape(stem)}(?![\w])", quoted):
            fail(r, "not described in docs/architecture.md (add it to the source map)")
    for doc in ("AGENTS.md", "README.md", "docs/architecture.md"):
        text = (ROOT / doc).read_text(encoding="utf-8")
        for ref in (c for c in inline_code(text) if " " not in c):
            if any(c in ref for c in "*<>{}$%") or not re.match(r"^(src|tools|tests|docs|\.github)/", ref):
                continue
            if not (ROOT / ref.rstrip("/")).exists():
                fail(doc, f"names {ref}, which does not exist")


def check_headers(files):
    """Every source file in src starts with '// <name> - <what it is>.' (.inl files with their path under src/mod; assembly
    with ';' for '//')."""
    for p in files:
        r = rel(p)
        if p.suffix not in SOURCE_SUFFIXES or not r.startswith("src/"):
            continue
        name = p.relative_to(ROOT / "src/mod").as_posix() if p.suffix == ".inl" else p.name
        comment = ";" if p.suffix == ".asm" else "//"
        first = p.read_text(encoding="utf-8").split("\n", 1)[0]
        if not first.startswith(f"{comment} {name} - "):
            fail(r, f"first line should be '{comment} {name} - <what this file is>.'")


def check_mod_includes(files):
    """vrprobe.cpp includes every section file of src/mod exactly once, and nothing that does not exist."""
    main = ROOT / "src/mod/vrprobe.cpp"
    incs = re.findall(r'^#include "([^"]+\.inl)"', main.read_text(encoding="utf-8"), re.M)
    sections = {p.relative_to(ROOT / "src/mod").as_posix() for p in files if p.suffix == ".inl" and rel(p).startswith("src/mod/")}
    for i in sorted(set(incs)):
        if incs.count(i) > 1:
            fail("src/mod/vrprobe.cpp", f"includes {i} {incs.count(i)} times")
        if i not in sections:
            fail("src/mod/vrprobe.cpp", f"includes {i}, which does not exist")
    for s in sorted(sections - set(incs)):
        fail(f"src/mod/{s}", "not included by src/mod/vrprobe.cpp (section files are compiled only through it)")


def check_cmake_lists(files):
    """Every source file of the separately compiled modules is listed in CMakeLists.txt."""
    cmake = (ROOT / "CMakeLists.txt").read_text(encoding="utf-8")
    for p in files:
        r = rel(p)
        if p.suffix in {".cpp", ".h", ".asm"} and r.startswith(("src/xr/", "src/music/", "src/gamecam/", "src/launcher/")):
            if '"${SRC}/' + r[len("src/"):] + '"' not in cmake:
                fail(r, "not listed in CMakeLists.txt")


def main(sizes=None):
    """sizes: a dict to receive the file-lines debt (tools/lint.py). Run on its own, files over the limit fail unless the
    baseline allows their size."""
    standalone = sizes is None
    sizes = {} if standalone else sizes
    errors.clear()
    files = repo_files()
    check_text(files)
    check_sizes(files, sizes)
    check_headers(files)
    check_mod_includes(files)
    check_cmake_lists(files)
    check_docs(files)
    if standalone:
        base = {}
        bl = ROOT / "tools/lint_baseline.txt"
        if bl.exists():
            for line in bl.read_text(encoding="utf-8").splitlines():
                if line.strip() and not line.startswith("#"):
                    count, check, path = line.split(maxsplit=2)
                    base[(check, path)] = int(count)
        for key, n in sorted(sizes.items()):
            if n > base.get(key, 0):
                fail(key[1], f"{n} lines (limit {MAX_LINES}): split it by concern")
    for e in errors:
        print(e)
    print(f"check_repo: {len(errors)} problem(s)" if errors else "check_repo: ok")
    return 1 if errors else 0


if __name__ == "__main__":
    sys.exit(main())
