# Dirt Town VR

A VR mod for **Dirt Town (Early Access)** (`dirttown.exe`, SDL3 / Direct3D 12). It gives you real stereo 3D, head
tracking, a floating menu/HUD panel and motion-rig output (SimHub) through **OpenXR / SteamVR**. Made by Laffer.

Nothing is injected and the game files are not changed. The game uses SDL3 with SDL's "dynamic API" enabled, so a DLL
can be named in an environment variable and supplies the SDL functions instead. The mod (`vrprobe.dll`) wraps the real
SDL (`SDL3_real.dll`), reads the camera and draw data and renders the scene for both eyes.

**Discord:** questions, feedback and bug reports go to the [Dirt Town VR
channel](https://discord.com/channels/747967102895390741/1576100659965722734) (you need to be a member of that Discord
server for the link to open).

Tested headsets:

- Pimax Dream Air on SteamVR (main development headset)
- Pico 4 with Virtual Desktop (VDXR, Virtual Desktop's own OpenXR runtime)

Other OpenXR headsets and runtimes should work but are untested. With VDXR, set FORCE in the launcher to OFF so the game
uses VDXR instead of SteamVR.

**No headset?** The Flat Earth Edition (`DirtTown SimHub FFB.exe`) runs the game on the monitor with only the SimHub
motion output and force feedback. See "Flat Earth Edition" below.

---

## 1. Requirements

- Windows 10/11, a GPU that runs the game well at the headset's resolution (the game is drawn twice per frame).
- Dirt Town (Early Access), Steam version, Direct3D 12 (the default). The demo is still found by the launcher but is no
  longer tested.
- SteamVR installed, or another OpenXR runtime such as Virtual Desktop's VDXR. The launcher starts the game with
  SteamVR's OpenXR runtime by default (FORCE: ON), so SteamVR does not have to be the system default; turn FORCE off to
  use the system's active runtime.
- Optional: SimHub, for motion rigs / bass shakers.

## 2. Install

1. Download `DirtTownVR-vX.Y.Z.zip` from the [Releases](https://github.com/Laffer/DirtTownVR/releases) page and unzip it
   anywhere (not into the game folder). Keep the layout: `DirtTown vr launcher.exe` with the `mod` folder next to it.
2. Close the game and run **`DirtTown vr launcher.exe`**. It finds Dirt Town through Steam (or use BROWSE).
3. Press **INSTALL AND UPDATE**. This copies the mod into the game folder; your settings (`vrprobe.ini`) are kept.
4. Start SteamVR and press **LAUNCH**.

The zip has two launchers that use the same mod files and settings; start the one you want:

- **`DirtTown vr launcher.exe`**: the VR mod (headset).
- **`DirtTown SimHub FFB.exe`**: no headset, the game on the monitor with SimHub motion and force feedback (the Flat
  Earth Edition, see below).

To update, download the new zip and press INSTALL AND UPDATE again: the MOD FILES line tells you when the game folder
has an older version. See section 3 for everything the launcher does.

## 3. Launcher (`DirtTown vr launcher.exe`)

A small program in the look of the game's menus:

- **Game folder:** found automatically through Steam's library folders, or set with BROWSE (remembered in
  `DirtTownVR.ini`).
- **Install mod files:** copies `vrprobe.dll`, `SDL3_real.dll` and the `simhub` folder into the game folder (an existing
  `vrprobe.ini` is never overwritten). Close the game first.
- **Checklist:** game found, mod files installed (and up to date), SteamVR installed, the OpenXR runtime the game will
  use, and that runtime running. With FORCE off and another runtime as the system default (Virtual Desktop, Meta Quest
  Link, ...), it checks that runtime instead of SteamVR, and LAUNCH only warns about the runtime actually used. Each
  problem has its fix written next to it.
- **Keybinds:** click a key (recenter, VR menu, first person, mouse block, screenshot), press the new key. They are
  saved straight into `vrprobe.ini`; RESET KEYS restores the defaults. Do this while the game is closed. Controller,
  joystick and wheel buttons are set in the VR menu (Buttons tab).
- **Uninstall:** removes `vrprobe.dll`, `SDL3_real.dll` and the `simhub` folder from the game folder (after a
  confirmation), and optionally your settings and logs. The game itself is not touched.
- **Force SteamVR as the OpenXR runtime** (FORCE: ON, the default): the game is started with `XR_RUNTIME_JSON` pointing
  at SteamVR's own OpenXR file, so it works even when another runtime is the system default. No admin rights or registry
  changes.
- **Match headset projection:** a switch under the keybinds. Turn it on if you have double vision in-game (it is the
  same setting as in the VR menu, View tab). It takes effect the next time the game starts.
- **Installed version:** the MOD FILES line shows which version is in the game folder. If it differs from the version in
  this package, the line turns to a warning and tells you to press INSTALL AND UPDATE.
- **Launch / Show log:** LAUNCH starts `dirttown.exe` with the mod (it warns if SteamVR is not running). SHOW LOG opens
  `vrprobe.log`.
- **Collect logs:** COLLECT LOGS zips `vrprobe.log`, `vrprobe_couple_trace.csv`, `vrprobe.ini`, SteamVR's
  `vrcompositor.txt` and `vrserver.txt`, and an `info.txt` into `DirtTownVR-logs-<date>-<time>.zip` on your desktop.
  Send that zip when reporting a problem.

## 4. Launch

1. Start **SteamVR** and put the headset on / make sure it is tracking.
2. Press **LAUNCH** in the launcher. It starts `dirttown.exe` with the mod.
3. When the headset starts tracking, a 5 s countdown appears in front of you and then the view is recentered once. Sit
   in your normal driving position during the countdown. You can recenter any time (default key F7).

`vrprobe.log` is written in the game folder and `vrprobe.ini` (settings) is created there on the first run.

Without the launcher (advanced): set the Steam launch options for Dirt Town to `cmd /c "set SDL3_DYNAMIC_API=C:\path o
rprobe.dll&& %command%"` (no space before `&&`), pointing at the installed `vrprobe.dll`.

If a box says *"Couldn't load an overriding SDL library"*, the path to `vrprobe.dll` is wrong or `SDL3_real.dll` is
missing. Press INSTALL AND UPDATE in the launcher again.

## 5. Quick start

- **F4** opens the VR options panel (also LB + RB held 2 s on a gamepad). Numpad **7 / 9** change tab, **8 / 2** select
  a row, **4 / 6** change the value, **5** runs an action (NumLock on). Closing the panel saves your settings.
- **F7** recenters the view.
- **F1** turns the mouse block on/off (see below).
- **Print Screen** saves a screenshot of both eyes (left | right) to the `screenshots` folder next to the mod; with the
  VR menu open the menu is saved too.
- The backslash-area key (`0xDC` on many layouts) toggles first person on foot. Rebind it in the panel.
- The menus and HUD float in front of you as a panel. Move the real mouse as usual, the cursor is drawn on the panel.

## 6. Features

### Stereo VR and head tracking

- True stereo: both eyes are rendered every game frame, with the headset's own field of view and your head position
  (leaning and moving your head works).
- **World scale** and **eye height** adjustments in the panel (default scale 1.0).
- **Match headset projection** (View tab, off by default): renders each eye with the headset's own asymmetric view
  frustum and submits exactly that field of view, instead of a symmetric one. Try it if the picture looks doubled (as if
  the IPD were too large) when the SteamVR dashboard is closed but fine when it is open.
- **Render scale** (50-150 %, step 5): the game's resolution as seen by the mod. Press 5 on the row to apply.
- **Downscale above 100 % render scale** (View tab, default Mod): with render scale above 100 %, the mod shrinks the eye
  images to the 100 % size with a sharp Mitchell filter in linear light, instead of the headset runtime's simple filter.
  Cleaner supersampling for the same render cost. OpenXR only.
- **Mirror** on the desktop window: off, current eye, or side by side. Loading screen in the headset while the game
  loads.
- Auto-recenter countdown at the start (can be switched off).

### Menus and HUD

- The game's UI is shown as a floating panel (width and distance adjustable). The mouse cursor appears on it when the
  mouse moves (auto-hide, always or never).

### First person on foot

- Moves the eye from the chase camera into the character's head and hides the character. Eye height, forward offset and
  pitch can be tuned. It pauses automatically inside vehicles.

### Vehicles

- **Cab position lock** (default 100 %): the camera is locked to the cab, so the world does not sway when you move your
  head or the vehicle bounces.
- **Seat held still:** the game's driver seats ride on a spring and the cockpit view rode with them. The mod sets every
  vehicle's seat travel to zero as the game loads it, so the seat does not bounce the view (`game data:` lines in
  `vrprobe.log`).
- **Cab rotation lock** (default on): in the cockpit the view rotation is taken from the cab itself, not from the game
  camera, so the cab stays fixed around you and head coupling errors cannot turn the world.
- **Game camera control:** the game only draws what its camera sees. A few seconds into play the mod finds the
  game's renderer and from then on gives it a camera that points where you look, with a field of view that covers the
  whole headset view. The mouse and the right stick turn your view as a body turn, and the game's button prompts stay
  on your controller. The log says `gamecam: camera hook on` when this works.
- **Head-coupled camera:** the fallback for when the mod cannot find the game's camera (a game update can cause that).
  It feeds small mouse movements to the game so the game's own camera follows your head. It calibrates the mouse
  sensitivity the first time (about a second of wobble, keep the mouse still). Default: horizontal only. With it, set
  the game's own FOV slider as wide as it goes (the game maximum is 110).

### Mouse block while driving

- **F1** (rebindable, Bindings tab) blocks the real mouse's motion and wheel in the game, so a bumped mouse does not
  turn the cab. Mouse buttons still work, head coupling and gamepads are unaffected, and menus that show a cursor still
  get the mouse. It only acts in the vehicle cockpit view. It starts **on** ("Cockpit mouse lock", 1st person tab and
  launcher; turn that off to start without it): in the cockpit the mouse would only move the character's head in the
  seat. The key is not passed on to the game.

### Image dump

- **Shift + the key left of 1** (tilde on US keyboards, section sign on Finnish) saves the left and right eye images as
  half-size PNGs plus a `.txt` with the eye poses, FOV and frustum numbers (`vrprobe_dump_*` in the game folder).
  COLLECT LOGS in the launcher adds the newest ones to the zip. Use it when something looks wrong in the headset.

### Mouse in the menu

While the VR menu is open the mouse moves a cursor in the menu: click tabs and rows, click the arrows beside a value to
change it, click buttons and checkboxes, or use the wheel over a row. To move the menu, hold the left button on its
title ("VR OPTIONS") and drag; it turns to keep facing you and stays there next time. Right click on the title puts it
back in the centre.

### Foveated rendering (Foveated tab)

- Fixed foveation uses variable rate shading: the middle of each eye image is shaded at full detail and the outer parts
  at a lower rate, which saves GPU time. It needs a GPU with **VRS tier 2** (NVIDIA RTX / GTX 16 series, AMD RDNA 2 or
  newer, Intel Arc). The status row tells you if it is active or not supported. It is **off by default**.
- **Sharp zone**: size of the full-detail area (% of half the image). **Blend zone ends at**: where the lowest rate
  starts. **Strength**: Mild, Balanced, Aggressive. **Centre X / Y**: move the sharp zone if the lens centre is not the
  middle of the image.
- Only the game's 3D scene passes are affected, not the UI panel. Settings apply as soon as you change them.
- **Show foveated zones (debug)** tints each eye: green = full detail, yellow = medium, orange/red = reduced, white
  rings = zone borders, white cross = centre. Use it in Fixed or Tracked mode to see where the sharp area is; turn it
  off for normal play (`fov_debug` in the ini).
- **Tracked** mode moves the sharp area with your eyes (needs eye tracking through SteamVR, e.g. Pimax Dream Air). When
  there is no gaze data it falls back to the fixed centre. The Foveated tab shows the live gaze angles.

### Controller and button bindings (Buttons tab)

- Bind **any button of a gamepad, joystick, wheel or button box** to: VR menu, recenter, first person, mouse block.
- Select the row, press 5, then press the button (hold several for a chord, Esc cancels, 4 clears). Buttons that are
  already held when you start are ignored, so latching switches do not get in the way. Up to 128 buttons per device.
- Each binding has its own **hold time** (Instant to 10 s, default Instant).
- Built-in gamepad defaults when nothing is bound: hold **LB + RB** 2 s = VR menu, hold **LB** 2 s = recenter. With the
  menu open: D-pad / left stick navigate and change values, A = action, B = close and save, LB / RB = previous / next
  tab. Menu presses do not reach the game.

### Music player (Music tab)

- Plays **your own music** (MP3, FLAC, WAV, M4A / AAC / ALAC, WMA; OGG / Opus if Windows has the codec) or **internet
  radio** (MP3 / AAC streams) inside the game, with Windows' own decoders. Nothing extra to install.
- **Music folder**: your Windows Music folder, or choose one with FOLDER in the launcher (MUSIC PLAYER row). Subfolders
  are included. "Music folder [5 = rescan]" in the Music tab reads it again.
- **Radio stations**: `radio.txt` next to `vrprobe.ini`, one station per line as `Name | stream address` (http or https;
  .pls / .m3u links work). RADIO STATIONS in the launcher opens it in Notepad; an example list is created on first use:
  English simulator radios first (TruckersFM, Simulator Radio, TruckSimFM, BigRig FM, TruckStopRadio), then country,
  easy listening, dance, rock, synthwave, ambient, deep house and five more SomaFM stations. "Radio stations [5 =
  reload]" reads it again.
- **Controls**: the keyboard media keys (play / pause, next, previous) work by default. Source switch and show / hide
  player keys can be set in the Bindings tab, and all five on controller / joystick / wheel buttons in the Buttons tab.
  The Music tab has play / pause, next, previous, source, volume, shuffle and the popup settings.
- **Popup**: a card under your view shows the track or station, artist and album (radio: the song now playing),
  progress, state and volume for a few seconds whenever something changes (popup time, default 5 s). The show / hide
  player key keeps it up until pressed again. It is hidden while the VR menu is open and in flat mode. "Player opacity"
  (Music tab, 10..100 %) makes the card see-through, in the cab too.
- **In the cab**: in a vehicle (cockpit view), choose "Place player in this cab" in the Music tab. The menu closes and
  the card follows your view for 3 seconds: look at the dashboard spot you want, and it stays there, moving with the
  vehicle like a car radio. Each cab gets its own spot and is recognised by its parts when you get in again (4 on the
  row clears it). "Player in the cab" sets when it shows there: Always (default), On changes, or Off. "Placing distance"
  sets how far ahead it is put. To fit it over the cab's own radio, use the rows under it: "Cab player size" (this cab's
  card, 0.5 cm steps) and Move left / right, down / up, away / nearer (0.5 cm) and Turn, Tilt, Roll (1 degree), in the
  card's own directions; hold 4 / 6 to repeat. While one of these rows is selected the card stays visible with the menu
  open. It needs the cockpit position lock (on by default); elsewhere the popup shows under your view.
- The player starts the first time you use it, or with the game if "Play music when the game starts" is on. Your last
  track or station is remembered.

### SimHub motion output

- Sends the vehicle's motion to SimHub as an external sim (UDP, `127.0.0.1:30777`, about 100 Hz): speed, yaw / pitch /
  roll, surge / sway / heave, plus the **vehicle name and id**.
- Only while you are in a vehicle. Values come from the cab part's real movement, so turning the camera or moving the
  mouse does not create motion. In third person the values are held and the accelerations fade to zero (third-person
  motion is not supported).
- Switching between cockpit and third person eases the output over a short time ("View switch smoothing"). "Motion
  smoothing" sets the filter (20-500 ms).
- **Vehicle detection** is automatic from the bottom-left HUD panel (truck, loaders, hauler, dozer), or you can choose
  the vehicle by hand ("Vehicle for SimHub profile"). Use the vehicle id in SimHub to switch motion profiles
  automatically.
- Experimental: SimHub output is **off by default**. Turn it on in the SimHub tab. The live pitch / roll / speed being
  sent is shown there.

#### SimHub setup

0. (Optional) **INSTALL SIMHUB DEFINITION** in the launcher copies `Dirt Town.simdef` and `icon.jpg` to a folder you
   choose (it opens at SimHub's `ExternalSims` folder if it exists).
1. Keep the `simhub` folder (with `Dirt Town.simdef` and `icon.jpg`) next to `vrprobe.dll`. The mod registers the
   definition when the game starts (a `.simlink` file under `%LocalAppData%\SimHub\ExternalSims\Registrations`). Restart
   SimHub once afterwards so it picks the game up.
2. In SimHub, pick "Dirt Town" as the game, set up your motion profile(s).
3. In the VR panel, SimHub tab: switch "SimHub motion output" on. Note: the SimHub profiles are placeholders, and
   vehicle detection only knows the truck, loaders, hauler and dozer so far.
4. For automatic profile switching, use the game's vehicle id (`truck`, `loaders`, `hauler`, `dozer`) in SimHub's
   profile / car filter.

### Flat Earth Edition: SimHub and force feedback without VR

`DirtTown SimHub FFB.exe` is a second launcher for players without a headset. It installs the same mod files and starts
the game with no VR at all: the game looks and plays exactly as normal, and the mod only reads the vehicle for the
SimHub motion output and the force feedback (wheel and FFB joystick).

- SteamVR is not needed and is never started.
- The launcher is the settings menu. Three tabs hold every SimHub, force feedback and effect setting of the VR menu:
  - **SIMHUB:** motion output on / off, UDP port, motion strength, tilt limit, motion smoothing, view switch smoothing,
    vehicle for the SimHub profile, and INSTALL SIMHUB DEFINITION.
  - **FORCE FEEDBACK:** on / off, wheel and joystick device and strength, invert direction, force feedback in third
    person, and TEST FORCES (runs in the game).
  - **EFFECTS:** each effect's share for the wheel and the joystick (0..300 %).
- Click **-** / **+**, or turn the mouse wheel over a value (right click also steps down). Changes are saved to
  `vrprobe.ini` at once, and a game started from this launcher picks them up within a second, so you can tune the forces
  while driving. The line under the tabs shows what the game is doing (sending motion, which vehicle, the force feedback
  devices).
- The settings are the same `vrprobe.ini` as the VR edition, so both launchers share them.
- Wheel and joystick device lists come from the last game start (start once with force feedback ON).
- Button bindings (motion output toggle, bucket dump) are set in the VR menu's Buttons tab; without a headset add them
  to `vrprobe.ini` by hand (`bind4_*`, `bind5_*`).

## 7. The options panel

| Tab | Contents |
| --- | --- |
| View | pitch offset, eye height offset, world scale, both eyes every frame, desktop mirror, loading screen, render scale, headset projection, play flat on the monitor |
| 1st person | first person on foot, eye height / forward / pitch, cockpit position and rotation lock, cockpit mouse lock, face cab forward on entering |
| Comfort | head-coupled camera, axes, recalibrate mouse sensitivity, comfort vignette, dynamic resolution, steady game clock, performance overlay |
| UI & input | UI panel width and distance, mouse cursor mode and hide delay, recenter now, auto-recenter and countdown, mouse smoothing |
| SimHub | motion output on/off, UDP port, motion smoothing, view switch smoothing, vehicle for SimHub profile, live values and status |
| Bindings | keys: recenter, panel, first person, mouse block, screenshot, VR / flat switch, music play / pause, next, previous, source switch, show player (click or press 5, then the new key) |
| Buttons | controller / joystick button bindings and their hold times (scrolls) |
| Foveated | fixed foveated rendering (variable rate shading) and eye-tracking status |
| Music | music player: source, play / pause, next, previous, volume, shuffle, popup, autoplay, player in the cab (place, size, distance), music folder, radio stations |

### Flat mode (VR / monitor switch)

Press the VR / flat switch key, **F10** by default, in game (or a controller button bound to it, or choose "Play flat on
the monitor" in the View tab of the VR menu) to play on the monitor without restarting. The game then uses its own
camera and field of view, renders at 100 % (the render scale applies again in VR) with the present mode the game chose
(normally vsync), and the mod does not hide your character or block the mouse. The headset shows a "FLAT MODE" panel.
The same key or button, the VR menu key or the gamepad VR menu gesture switches back to VR. Rebind the key in the
launcher (KEYBINDS, VR / FLAT SWITCH) or in the VR menu Bindings tab. A controller, joystick or wheel button and its
hold time go in the Buttons tab (`flat_key`, `bind6_*` in vrprobe.ini). Force feedback, SimHub output and controller
bindings keep working in flat mode. Every start begins in VR.

## 8. Settings file

`vrprobe.ini` (next to `vrprobe.dll`) is written when you close the panel. Everything in it can be changed in the panel.
Some useful keys:

| Key | Default | Meaning |
| --- | --- | --- |
| `recenter_key`, `panel_key`, `fp_key`, `mouse_block_key`, `screenshot_key`, `flat_key` | F7, F4, 0xDC, F1, 0x2C (Print Screen), F10 | keys (`F1`..`F24`, letters, digits, `Num0`..`Num9`, or a hex virtual-key code like `0x24`) |
| `world_scale` | 1.0 | world scale |
| `cab_pos_pct` | 100 | cockpit position lock |
| `cab_rot_lock` | 1 | cockpit rotation lock (view rotation from the cab) |
| `couple_head` | 1 | head-coupled camera |
| `render_scale_pct` | 100 | render scale |
| `match_headset_fov` | 0 | 1 = render with the headset's own projection |
| `aa_downscale` | 1 | 1 = the mod downscales eye images rendered above 100 %, 0 = the headset runtime does |
| `backend_openvr` | 0 | 1 = use OpenVR instead of OpenXR (experimental; no eye tracking; the comfort vignette is one overlay for both eyes; needs `openvr_api.dll`) |
| `fov_mode` | 0 | foveation: 0 off, 1 fixed, 2 tracked (eyes) |
| `fov_inner_pct` / `fov_outer_pct` | 40 / 75 | sharp zone and blend zone size |
| `fov_strength` | 1 | 0 mild, 1 balanced, 2 aggressive |
| `fov_x_pct` / `fov_y_pct` | 0 / 0 | sharp zone centre offset |
| `simhub_on`, `simhub_port` | 0, 30777 | SimHub output |
| `simhub_smooth_ms`, `simhub_ramp_s` | 100, 0.8 | SimHub smoothing |
| `simhub_strength_pct` | 100 | scales the tilt and accelerations sent to SimHub (0..200) |
| `simhub_tilt_max_deg` | 60 | pitch / roll are soft-limited to this many degrees |
| `diag_joy` | 1 | 1 = log joystick axes and the game's force feedback calls to vrprobe.log (diagnostics) |
| `dyn_res`, `dyn_res_min_pct` | 0, 70 | dynamic resolution on/off and its lowest render scale; the Render scale setting is its maximum |
| `vignette_mode`, `vignette_pct`, `vignette_turn_deg` | 0, 50, 8 | comfort vignette: 0 off, 1 dynamic (follows how fast the game camera turns), 2 always; strength 10..300 (100 = the old maximum); dynamic mode starts at this camera turning rate (deg/s, 0..360) and is full 52 deg/s above it; hidden while the VR menu is open |
| `game_clock_steady` | 1 | 1 = the game's clock moves in headset frame steps, so turning vehicles rotate evenly |
| `recenter_on_vehicle` | 0 | 1 = 1.5 s after getting into a vehicle, turn the cockpit view to face the cab's forward from the seat (your head direction at that moment does not matter) |
| `simhub_vehicle` | 0 | 0 = automatic, 1..4 = truck, loaders, hauler, dozer |
| `screenshot_size_pct` | 50 | screenshot size: 100, 50 or 25 % |
| `bindN_dev`, `bindN_btn`, `bindN_hold_s` | empty | button bindings (N = 0 menu, 1 recenter, 2 first person, 3 mouse block, 4 motion output, 5 bucket dump, 6 VR / flat switch, 7-11 music play / pause, next, previous, source switch, show player) |
| `music_folder` | empty | music folder (empty = your Windows Music folder) |
| `music_play_key`, `music_next_key`, `music_prev_key`, `music_source_key`, `music_show_key` | 0xB3, 0xB0, 0xB1, none, none | music player keys (media keys by default; `none` = unbound) |
| `music_source`, `music_volume`, `music_shuffle` | 0, 60, 0 | 0 local music, 1 internet radio; volume 0..100; shuffle |
| `music_popup`, `music_popup_s`, `music_autoplay` | 1, 5, 0 | player popup on changes and its time in seconds; start playing with the game |
| `music_opacity_pct` | 100 | music card opacity (10..100 %) |
| `menu_offset_x`, `menu_offset_y` | 0, 0 | where the VR menu was dragged, as a share of its distance (right, up) |
| `music_cab_mode`, `music_cab_width_cm`, `music_cab_place_cm` | 2, 20, 60 | player in the cab: 0 off, 1 on changes, 2 always; card width; placing distance |
| `music_cab_1` .. `music_cab_32` | empty | the spot, rotation and size of the card in each cab, and the cab's part layout it is recognised by (written by "Place player in this cab" and the adjust rows) |

To reset everything, delete `vrprobe.ini`.

## 9. Known limits and tips

- **Culling:** the game decides what to draw with its own camera. Game camera control points it where you look with
  a field of view that covers the headset; the game draws more than on a monitor, which costs some frame time.
- **GPU load:** both eyes are rendered every frame. If the frame rate is low, lower the game's resolution or the render
  scale, or switch "Both eyes every frame" off (alternate-eye mode).
- **Third person:** works for viewing, but SimHub motion is held there. Head coupling and the cab lock apply in the
  cockpit and on foot.
- **Game updates** can change the engine's data layout and break the mod. The log (`vrprobe.log`) says what it found and
  what it did.
- **F10** (rebindable) switches between VR and flat play on the monitor (see "Flat mode" below).
- Debug keys: **F9** traces one frame, **F11** swap eyes. `vrprobe_couple_trace.csv` records head-coupling data.

## 10. Troubleshooting

| Problem | Try |
| --- | --- |
| Game starts, no VR image | SteamVR running first? SteamVR set as the OpenXR runtime? Check `vrprobe.log` for `OpenXR session running`. If the session state stops at 3 (never 4 and 5) SteamVR is not showing the game: the SteamVR dashboard or Home is in front or the headset is asleep. Click "Resume Game" in the dashboard or put the headset on. The log says so after 6 s. |
| Buttons do not register | The log lists `joysticks found`: is your device there? Press 5 on the binding row and then the button. |
| Mouse does not move the view | "Mouse block while driving" on? Press F1 again. It only blocks in the cockpit view. |
| SimHub shows no game or data | Output on in the SimHub tab? `simhub` folder next to `vrprobe.dll`, SimHub restarted, UDP port 30777 free. |
| Objects pop out when turning your head | Look for `gamecam: camera hook on` in `vrprobe.log`. Without it the head-coupled camera is used: keep it on, set the game FOV slider high, recalibrate the mouse sensitivity (Comfort tab). |
| My saves are gone after installing the mod | They are not deleted. Versions before v0.9.90 put a `steam_appid.txt` in the game folder, and with it the game keeps its saves in `<game folder>\out\home\<Steam id>\saves` instead of `%APPDATA%\Dirt Town\<Steam id>\saves`. Update to v0.9.90 or later and press INSTALL AND UPDATE (it removes the file), or delete `steam_appid.txt` and `vrprobe_appid.created` from the game folder yourself. Saves made while the file was there stay in the `out\home` folder; copy them across by hand if you want them (back up the normal saves folder first). |
| Wrong vehicle in SimHub | Choose the vehicle by hand in the SimHub tab. Send `vrprobe.log` if detection fails. |

Report problems in the [Discord channel](https://discord.com/channels/747967102895390741/1576100659965722734). When
reporting a problem, send `vrprobe.log` (and `vrprobe_couple_trace.csv` for head-coupling issues) together with a short
description of what you did and saw.

## 11. Files

| File | What it is |
| --- | --- |
| `vrprobe.dll`, `SDL3_real.dll` | the mod and the real SDL (keep together) |
| `DirtTown vr launcher.exe`, `DirtTownVR.ini` | the launcher and its saved game folder |
| `DirtTown SimHub FFB.exe`, `DirtTownSimHubFFB.ini` | the Flat Earth Edition launcher (no VR: SimHub and force feedback) and its saved game folder |
| `vrprobe_status.txt`, `vrprobe_ffbtest.req` | Flat Earth Edition: the running game's status for its launcher, and the launcher's force test request |
| `vrprobe.ini` | your settings (created at first run) |
| `vrprobe.log`, `vrprobe_couple_trace.csv`, `vrprobe_perf.csv` | logs, rewritten every run (`vrprobe_perf.csv`: CPU and GPU time of every frame; the log's `timing:` lines summarise it) |
| `simhub\Dirt Town.simdef`, `simhub\icon.jpg` | SimHub definition and icon |
| `radio.txt` | internet radio stations for the music player (`Name \| address` per line) |
| `CHANGELOG.md` | history of every version and what changed |

## Third-party code

The mod includes MinHook (Copyright (C) 2009-2017 Tsuda Kageyu, BSD 2-clause licence, `mod\MinHook-LICENSE.txt`).

## Building from source (developers)

Not needed to play: the release zip is ready to use. Needs Visual Studio 2022 (C++ desktop workload) and CMake 3.20+. In
the repository folder:

    cmake -S . -B build -A x64
    cmake --build build --config Release

The first run downloads SDL 3.4.0, the OpenXR loader and OpenVR, and patches SDL a little. The result in `build\Release`
has the same layout as the release zip. If the game's own SDL is newer than 3.4.0, raise `GIT_TAG` in `CMakeLists.txt`.
Source: `src\mod` (the mod, `vrprobe.dll`), `src\xr` (OpenXR / OpenVR), `src\music` (the music player), `src\launcher`
(both launchers). See `docs/architecture.md` for how the code fits together.
