// paint.cpp - painting the main window.
// Part of the launcher; state and helpers shared between its files are declared in launcher_internal.h.
#include "launcher_internal.h"

void paint(HDC hdc) {
    const int pw = static_cast<int>(W * g_scale);
    const int ph = static_cast<int>(H * g_scale);
    Bitmap bmp(pw, ph, PixelFormat32bppPARGB);
    Graphics g(&bmp);
    g.SetSmoothingMode(SmoothingModeAntiAlias);
    g.SetTextRenderingHint(TextRenderingHintAntiAlias);
    g.ScaleTransform(g_scale, g_scale);
    g_btns.clear();

    // clipboard board, paper sheet, metal clip
    SolidBrush board(cBoard);
    g.FillRectangle(&board, 0.0f, 0.0f, W, H);
    SolidBrush shadow(Color(90, 0, 0, 0));
    SolidBrush paper(cPaper);
    SolidBrush const ink(cInk);
    g.FillRectangle(&shadow, 34.0f, 48.0f, W - 56.0f, H - 54.0f);
    g.FillRectangle(&paper, 28.0f, 40.0f, W - 56.0f, H - 54.0f);
    GraphicsPath clip;
    roundRect(clip, W / 2 - 66, 12, 132, 46, 8);
    SolidBrush clipB(Color(255, 150, 148, 142));
    SolidBrush clipD(Color(255, 96, 94, 90));
    g.FillPath(&clipB, &clip);
    Pen const clipP(Color(255, 96, 94, 90), 2.0f);
    g.DrawPath(&clipP, &clip);
    g.FillRectangle(&clipD, W / 2 - 40, 26.0f, 80.0f, 8.0f);

    // title
#ifdef DT_FLAT
    text(g, L"DIRT TOWN", g_fam, 40.0f, FontStyleBold, cInk, 52, 62, 480);
    text(g, std::wstring(L"SIMHUB & FORCE FEEDBACK  \x00B7  ") + LAUNCHER_VERSION + L"  \x00B7  MOD BY LAFFER", g_mono,
         12.0f, FontStyleRegular, cGrey, 54, 112, 560);
#else
    text(g, L"DIRT TOWN VR", g_fam, 40.0f, FontStyleBold, cInk, 52, 62, 480);
    text(g, std::wstring(L"LAUNCHER & SETUP  \x00B7  ") + LAUNCHER_VERSION + L"  \x00B7  MOD BY LAFFER", g_mono, 12.0f,
         FontStyleRegular, cGrey, 54, 112, 560);
#endif
    {  // red stamp, a little crooked
        GraphicsState const st = g.Save();
#ifdef DT_FLAT
        g.TranslateTransform(W - 178, 106);  // the bigger stamp clears the UPDATE LOG button
#else
        g.TranslateTransform(W - 150, 96);
#endif
        g.RotateTransform(-6.0f);
        Pen const sp(cRed, 3.0f);
        GraphicsPath p;
#ifdef DT_FLAT
        roundRect(p, -78, -25, 156, 50, 5);
        g.DrawPath(&sp, &p);
        text(g, L"FLAT EARTH", g_fam, 21.0f, FontStyleBold, cRed, -78, -23, 156, StringAlignmentCenter);
        text(g, L"EDITION", g_fam, 14.0f, FontStyleBold, cRed, -78, 2, 156, StringAlignmentCenter);
#else
        roundRect(p, -62, -22, 124, 44, 5);
        g.DrawPath(&sp, &p);
        text(g, L"VR READY", g_fam, 22.0f, FontStyleBold, cRed, -62, -15, 124, StringAlignmentCenter);
#endif
        g.Restore(st);
    }
    Pen const rule1(cInk, 2.5f);
    Pen const rule2(cInk, 1.0f);
    g.DrawLine(&rule1, 52.0f, 142.0f, W - 52.0f, 142.0f);
    g.DrawLine(&rule2, 52.0f, 147.0f, W - 52.0f, 147.0f);

    // game folder
    label(g, L"GAME FOLDER", 52, 158);
    text(g, g_gameDir.empty() ? L"(not found - press BROWSE)" : g_gameDir, g_mono, 13.0f, FontStyleRegular,
         g_gameDir.empty() ? cRed : cInk, 52, 180, 520, StringAlignmentNear, true);
    stampButton(g, B_BROWSE, L"BROWSE", W - 52 - 124, 170, 124, 32, false);
    stampButton(g, B_NEWS, L"UPDATE LOG", W - 52 - 112, 44, 112, 22, false);

    // checklist
    label(g, L"CHECKLIST", 52, 222);
    Pen dots(cDot, 1.4f);
    dots.SetDashStyle(DashStyleDot);
    float y = 246;
    for (auto const &c : g_checks) {
        const Color col = c.state == 0 ? cGreen : (c.state == 1 ? cAmber : cRed);
        const wchar_t *st = c.state == 0 ? L"OK" : (c.state == 1 ? L"CHECK" : L"MISSING");
        GraphicsState const gs = g.Save();
        g.TranslateTransform(52 + 36, y + 11);
        g.RotateTransform(c.state == 0 ? -3.0f : 2.5f);
        Pen const sp(col, 2.0f);
        GraphicsPath p;
        roundRect(p, -34, -10, 68, 20, 3);
        g.DrawPath(&sp, &p);
        text(g, st, g_fam, 13.0f, FontStyleBold, col, -34, -9, 68, StringAlignmentCenter);
        g.Restore(gs);
        constexpr float kLabelX = 140.0f;
        constexpr float kLabelW = 300.0f;
        constexpr float kForceRoom = 52.0f + 132.0f;  // the right margin, the FORCE button and a gap
        const bool runtimeLine = c.label.rfind(L"OPENXR RUNTIME", 0) == 0;  // carries the FORCE button
        text(g, c.label, g_fam, 15.0f, FontStyleBold, cInk, kLabelX, y + 1,
             runtimeLine ? W - kLabelX - kForceRoom : kLabelW);
        if (runtimeLine) {
            stampButton(g, B_XRFORCE, g_forceXr ? L"FORCE: ON" : L"FORCE: OFF", W - 52 - 124, y - 1, 124, 24, false);
        }
        if (!c.hint.empty()) {
            text(g, c.hint, g_fam, 12.0f, FontStyleRegular, cGrey, 140, y + 20, W - 140 - 52);
        }
        y += c.hint.empty() ? 28.0f : 42.0f;
        g.DrawLine(&dots, 52.0f, y - 3, W - 52.0f, y - 3);
    }

#ifdef DT_FLAT
    paintFlatTabs(g, y + 12.0f);
#else
    // keybinds
    const float ky = y + 10.0f;  // worst case (every check with a hint) still ends above the buttons
    label(g, L"KEYBINDS", 52, ky);
    text(g, L"click a key, then press the new one  (Esc cancels)", g_mono, 11.0f, FontStyleRegular, cGrey, 200, ky + 1,
         W - 200 - 52, StringAlignmentFar);
    for (int i = 0; i < NKEYS; i++) {
        const float ry = ky + 26 + static_cast<float>(i) * 32.0f;
        text(g, g_keys[i].label, g_fam, 15.0f, FontStyleBold, cInk, 52, ry + 4, 260);
        const float kx = 330;
        const float kw = 170;
        const float kh = 26;
        g_btns.push_back({B_KEY0 + i, RectF(kx, ry, kw, kh)});
        const bool armed = g_capture == i;
        const bool hot = g_hover == B_KEY0 + i;
        GraphicsPath p;
        roundRect(p, kx, ry, kw, kh, 5);
        SolidBrush fb(armed ? Color(255, 248, 226, 220)
                            : (hot ? Color(255, 250, 244, 226) : Color(255, 246, 240, 222)));
        g.FillPath(&fb, &p);
        Pen const kp(armed ? cRed : cInk, armed ? 2.4f : 1.8f);
        g.DrawPath(&kp, &p);
        Pen const kb(Color(120, 38, 34, 30), 3.0f);
        g.DrawLine(&kb, kx + 6, ry + kh + 1, kx + kw - 6, ry + kh + 1);
        text(g, armed ? L"PRESS A KEY..." : keyName(g_keys[i].vk), g_mono, 14.0f, FontStyleBold, armed ? cRed : cInk,
             kx, ry + 4, kw, StringAlignmentCenter);
    }
    stampButton(g, B_RESET, L"RESET KEYS", W - 52 - 124, ky + 26, 124, 32, false);
    text(
        g,
        L"Controller, joystick and wheel buttons: set them in the VR menu (F4), Buttons tab (VR / flat switch: Bindings tab).",
        g_fam, 12.0f, FontStyleRegular, cGrey, 52, ky + 26 + NKEYS * 32.0f + 2, W - 104);

    // option: match the headset projection (fixes double vision on some drivers)
    {
        const float oy = ky + 26 + NKEYS * 32.0f + 26.0f;
        stampButton(g, B_MATCH, g_matchFov ? L"ON" : L"OFF", 52, oy, 70, 28, g_matchFov);
        text(g, L"MATCH HEADSET PROJECTION", g_fam, 15.0f, FontStyleBold, cInk, 136, oy + 1, 400);
        hint(g, L"Use if you have double vision in-game.", cGrey, 136, oy + 20, W - 136 - 52);
        const float oy2 = oy + 50.0f;
        stampButton(g, B_OVR, g_useOvr ? L"ON" : L"OFF", 52, oy2, 70, 28, g_useOvr);
        text(g, L"USE OPENVR INSTEAD OF OPENXR", g_fam, 15.0f, FontStyleBold, cInk, 136, oy2 + 1, 500);
        hint(
            g,
            L"EXPERIMENTAL: no eye tracking (foveation stays centred). Menus, UI and loading screen are SteamVR overlays and may look off.",
            cRed, 136, oy2 + 20, W - 136 - 52, true);
    }

    {  // SimHub definition
        const float oy3 = ky + 26 + NKEYS * 32.0f + 26.0f + 100.0f;
        stampButton(g, B_SIMDEF, L"INSTALL", 52, oy3, 70, 28, false);
        text(g, L"INSTALL SIMHUB DEFINITION", g_fam, 15.0f, FontStyleBold, cInk, 136, oy3 + 1, 500);
        hint(
            g,
            L"Copies the Dirt Town SimHub definition and icon to a folder you choose. The SimHub profiles are placeholders.",
            cGrey, 136, oy3 + 20, W - 136 - 52);
        const float oy4 = oy3 + 50.0f;
        stampButton(g, B_DIAG, g_diagOff ? L"ON" : L"OFF", 52, oy4, 70, 28, g_diagOff);
        text(g, L"DISABLE DIAGNOSTICS", g_fam, 15.0f, FontStyleBold, cInk, 136, oy4 + 1, 500);
        hint(
            g,
            L"Stops the debug CSV traces and frame reports; vrprobe.log is still written. Keep this OFF when reporting a problem.",
            cGrey, 136, oy4 + 20, W - 136 - 52);
        const float oy5 = oy4 + 50.0f;
        stampButton(g, B_FFB, g_ffbOn ? L"ON" : L"OFF", 52, oy5, 70, 28, g_ffbOn);
        text(g, L"FORCE FEEDBACK (WHEEL / FFB JOYSTICK)", g_fam, 15.0f, FontStyleBold, cInk, 136, oy5 + 1, 500);
        auto const devLabel = [](const wchar_t *pre, const std::wstring &v) {
            std::wstring n = v.empty() ? L"AUTO" : (v == L"none" ? L"NONE" : v);
            if (n.size() > 18) {
                n = n.substr(0, 17) + L"\x2026";
            }
            return std::wstring(pre) + n;
        };
        const std::wstring sl = std::to_wstring(g_ffbStr) + L"%";
        const std::wstring sl2 = std::to_wstring(g_ffbStr2) + L"%";
        const std::wstring wl = devLabel(L"WHEEL: ", g_ffbWheel);
        const std::wstring jl = devLabel(L"STICK: ", g_ffbStick);
        stampButton(g, B_FFBWHEEL, wl.c_str(), 136, oy5 + 24, 214, 22, false);
        stampButton(g, B_FFBSTR, sl.c_str(), 354, oy5 + 24, 60, 22, false);
        stampButton(g, B_FFBSTICK, jl.c_str(), 428, oy5 + 24, 214, 22, false);
        stampButton(g, B_FFBSTR2, sl2.c_str(), 646, oy5 + 24, W - 52 - 646, 22, false);
        const float oy6 = oy5 + 56.0f;
        stampButton(g, B_MLOCK, g_mouseLock ? L"ON" : L"OFF", 52, oy6, 70, 28, g_mouseLock);
        text(g, L"LOCK MOUSE LOOK IN THE COCKPIT", g_fam, 15.0f, FontStyleBold, cInk, 136, oy6 + 1, 500);
        hint(
            g,
            L"The mouse does not turn the view while driving in the cockpit (from the start; the mouse block key still toggles it).",
            cGrey, 136, oy6 + 20, W - 136 - 52);
        const float oy7 = oy6 + 50.0f;  // v0.9.99 music player
        stampButton(g, B_MUSDIR, L"FOLDER", 52, oy7, 70, 28, false);
        text(g, L"MUSIC PLAYER", g_fam, 15.0f, FontStyleBold, cInk, 136, oy7 + 1, 300);
        stampButton(g, B_RADIO, L"RADIO STATIONS", W - 52 - 150, oy7, 150, 28, false);
        hint(g,
             (g_musFolder.empty() ? std::wstring(L"Music: your Windows Music folder") : L"Music: " + g_musFolder) +
                 L". Media keys play / skip; more in the VR menu, Music tab.",
             cGrey, 136, oy7 + 20, W - 136 - 52);
    }
#endif

    // buttons
    const float by = H - 14 - 24 - 56;
    stampButton(g, B_INSTALL, L"INSTALL AND UPDATE", 52, by, 180, 46, false);
    stampButton(g, B_UNINSTALL, L"UNINSTALL", 240, by, 112, 46, false);
    stampButton(g, B_LOG, L"SHOW LOG", 360, by, 96, 46, false);
    stampButton(g, B_COLLECT, L"COLLECT LOGS", 464, by, 126, 46, false);
    stampButton(g, B_LAUNCH, L"LAUNCH", 598, by, W - 52 - 598, 46, true);
    g.DrawLine(&rule2, 52.0f, by + 56.0f, W - 52.0f, by + 56.0f);
    text(g, g_status.empty() ? L"Ready." : g_status, g_mono, 12.0f, FontStyleRegular, g_statusRed ? cRed : cGrey, 52,
         by + 60, W - 104, StringAlignmentNear, true);

    Graphics wg(hdc);
    wg.DrawImage(&bmp, 0, 0, pw, ph);
}
