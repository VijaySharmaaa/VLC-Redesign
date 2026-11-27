# Progress

## Phase 0: build environment and baseline (2026-11-10)

### Done
- **Full build:** unmodified 3.0.x (3.0.25-dev, `c128d1f15c` plus the redesign kit) built for Windows x64 with the VideoLAN image `vlc-debian-win64-3.0:20260930101942` and prebuilt contribs (`7db859b5d7…`). It took 8 min 14 s and exited 0. Package: `D:\Projects\VLC\vlc-pkg`.
- **Fast loop:** `redesign/tools/qt-rebuild.sh` rebuilds only `libqt_plugin.dll`, strips it and copies it into the package in about 16 s per changed `.cpp`. Verified: after a rebuild, the harness still captures 7 of 7 states.
- **Test harness:**
  - `redesign/tools/harness.py` puts vlc.exe into states through the rc interface, sends keys through pywinauto (UIA) and takes screenshots with `redesign/tools/shot.ps1`.
  - It refuses to send keys unless the test VLC is the foreground window, and fails loudly if an expected window or state never appears.
  - 3 runs in a row captured 7 of 7 states each time.

### Baseline screenshots (stock 3.0.x UI)
`redesign/.local/baseline/` (not committed):
1. `01-main-idle`: main window, nothing loaded
2. `02-main-video-paused`: video paused at 0:10
3. `03-playlist`: playlist view (Ctrl+L)
4. `04-effects`: Adjustments and Effects (Ctrl+E)
5. `05-open`: Open Media (Ctrl+Shift+O)
6. `06-prefs`: Simple Preferences (Ctrl+P)
7. `07-main-audio`: audio-only file playing

### Findings
- **Accessibility baseline:** in the stock main window, 9 controls have no accessible name: both sliders (seek, volume) and 7 control-bar buttons. The menu items and title-bar buttons have names. The redesign must name every one (`harness.py names` checks this).
- **rc interface (`modules/control/oldrc.c`):** it refuses playlist and input commands while paused but still prints `returned 0 (no error)`. Scripts must resume with `pause` first.

### Manual test steps
- Run `py redesign/tools/harness.py baseline --vlc D:\Projects\VLC\vlc-pkg\vlc.exe`: 7 PNGs are written and no error is printed.
- Run `py redesign/tools/harness.py names --vlc D:\Projects\VLC\vlc-pkg\vlc.exe`: every control is listed, with a count of unnamed ones (9 at baseline).

## Step 3: spikes (2026-11-10)
Each spike is a throwaway branch. Full reports and evidence are in `D:\Projects\VLC\spike-results\<a-d>\` (not committed).

| Spike | Branch | Result |
|---|---|---|
| a. Frameless window, 40 px title bar | `spike/a-frameless-titlebar` | Works. Remove only the caption with Qt's `WindowsCustomMargins` and hit-test the title bar in `WM_NCHITTEST` (main HWND only). Snap layouts, Aero snap, resize, shadow, Alt+Space, maximize, F11 and dialogs all hold. **Don't use `DwmExtendFrameIntoClientArea`: it suppresses the snap-layouts flyout.** Gaps: minimal view keeps the bar; hiding the bar kills menu shortcuts. |
| b. Overlays above the video | `spike/b-video-overlay` | Works. One host tracks `VideoWidget`, with one frameless translucent `Qt::Tool` window per overlay (badge, bar, toast). The video shows through, positions track every layout change, the overlays aren't topmost and don't take focus, and there's no measurable CPU cost. Gap: drops on the bar must be forwarded. |
| c. Mica / dark title bar | `spike/c-mica-dark-titlebar` | Works with a limit. The runtime-loaded dark title bar follows the system setting. Mica needs the frame extended, which must cover only the title bar and sidebar: over the video area, the letterbox turns see-through. The forced Windows 10 and no-dwmapi fallbacks paint solid `--chrome`. Tie the palette and the title bar to one theme setting. |
| d. Spectrum visualizer | `spike/d-visualizer` | Works. A pass-through `qt_spectrum` audio filter submodule in the Qt plugin feeds time-stamped band levels to a bars widget. Tones light the right bars, silence and pause are flat, and it costs about 1.5% of one core. The `visual` module can't be styled. |

**Conflict between a and c:** spike c's Mica needs `DwmExtendFrameIntoClientArea`, which spike a found suppresses the snap-layouts flyout. Phase 2 must test whether extending only a 40 px top strip keeps the flyout; if not, use solid `--chrome` instead of Mica.

### Harness fix
- **Root cause:** setting `APPDATA` doesn't redirect VLC's config dir on Windows (`SHGetFolderPath`, `src/win32/dirs.c:282`), so test runs wrote the developer's real `vlc-qt-interface.ini`.
- **Fix:** the harness now uses VLC's portable mode (`dirs.c:260-275`) with a fresh `portable\` folder per session, and refuses any vlc.exe outside the project.
- **Verified:** a full baseline left the real `%APPDATA%\vlc` byte-for-byte unchanged.

## Phase 1: review fixes (2026-11-10)
Evidence and scripts: `D:\Projects\VLC\spike-results\p1-fix\` (not committed).

### Manual test steps
- Simple Preferences > Interface: open the Language, Theme and "Force window style" combos with the mouse in light and dark. Each list opens next to the combo, at item height, with every item visible and no scroller (the Language list is long and scrolls).
- Start with `MainWindow/QtStyle=NoSuchStyle` or `=System's default` in `vlc-qt-interface.ini`: the main window keeps the themed look. Save Simple Preferences: the key becomes `QtStyle=`.
- Open Media, Tab to "Show more options": an accent ring (>= 3:1) surrounds the label. The Play split button shows a themed arrow, not a black block.
- Windows high contrast (cannot be automated here): start VLC with a high-contrast theme on. The time tooltip, seek and volume sliders and round buttons use the system colours (text, window, highlight), not orange or grey tokens.
- Plugins and extensions with add-ons installed: rows of different types show different corner tints in both themes; all category labels and "Find more addons online" are fully visible.

### Edge cases (`redesign/docs/EDGE_CASES.md`), Phase 1
Evidence is in `D:\Projects\VLC\spike-results\p1-edge\` (audit), `...\p1-fix\` (after the fixes) and `...\p1-gate\` (readiness review). None of it is committed.

| Row | Result | Evidence or reason |
|---|---|---|
| Windows 10 vs 11; no crash when DWM APIs are missing | **pass** on 11 / **deferred** on 10 | Every DWM call returned S_OK on build 26300 (`p1-edge` t1–t7 logs). `win_theme.hpp` loads `DwmSetWindowAttribute` at runtime and returns `E_NOTIMPL` below build 17763 (dark) / 22000 (caption colour). The Windows 10 path was only read, not run: no Windows 10 machine. |
| Light/dark switch while running | **pass** | `WM_SETTINGCHANGE "ImmersiveColorSet"` → one reload per message; switching Follow → Dark → Light in Preferences flips every title bar and the palette (`p1-gate` 11-13, `gate2.out`). A theme forced on the command line wins over the saved value, as all VLC options do. |
| High-contrast mode | **fixed**, then **deferred** (live check) | Painted widgets ignored the system colours (code review); fixed in 499999c7eb. Not run: turning high contrast on changes the Windows theme. Manual step listed above. |
| Animations off | **n/a** | `Theme::duration()` returns 0 when they're off, but nothing animates yet (Phase 2+). |
| `-I skins2`; skins2 not affected by the theme | **pass** | The skin is unchanged; Qt dialogs opened from it are themed (`p1-edge\t7-montage.png`). |
| Theme switch while running in skins2 mode | **deferred** (known limit) | No Qt main window receives `WM_SETTINGCHANGE`; marked `shortcut:` in code (488556f87a). Restarting applies it. |
| `--qt-minimal-view` | **pass** | `p1-edge\t6c-main.png` |
| First run (privacy dialog) | **pass** | Themed with a dark title bar; Continue works (`t6a-privacy.png`). |
| Clean profile vs old `vlc-qt-interface.ini` | **pass** | Old ini with custom toolbars, `QtStyle=Windows` and missing recents restores correctly (`t5a-main.png`). |
| Old config with `qt-dark-palette=1` | **fixed** | The combo showed "Follow the system" while the app was dark; now shows Dark and migrates on save (ce4cd5a34f; `p1-edge\t5c`, `t5d` runs). |
| "Force window style: System's default" saved / unknown style | **fixed** | Fell back to the Vista style; now Fusion (a89919df99, `p1-fix\s2-compare.png`). |
| Every combo drop-down opens at a normal size | **fixed** | Popups were screen-high and blank (`p1-edge\t2c-popup.png`); fixed in f3fbe93595 + c661414531 (`p1-fix\s1-after-montage.png`). |
| Translations (German, RTL, CJK) | **deferred** | The package is built without NLS (`build.sh` without `-i` passes `--disable-nls`), so no `.mo` files exist to test with. To check with an installer build in Phase 6. |
| Keyboard: visible focus, Esc closes the top dialog | **fixed** / **pass** | Check box/radio focus was 1.84:1 and text-field rings 2.4:1 in light; now ≥ 4.6:1 (ab0ec2d740, b21f1d8f4a). Esc closes Preferences and Effects. |
| Screen reader names | **pass** (no regression) | `harness.py names`: 9 unnamed, same as the stock baseline (`p1-gate\names.log`). Naming them all is Phase 6. |
| Rapid open/close of Preferences/Effects (20×) | **pass** | GDI/USER handles stayed at 74/36; no crash. |
| Closing VLC with a dialog open | **pass** | Exit code 0 in 0.2 s. |
| Hotkeys | **pass** | Space, F, Esc, Ctrl+P, Ctrl+E (`p1-gate\gate3.out`). |
| Preferences Save/Cancel/Reset writing the same variables | **pass** (theme only) | The Theme combo writes `qt-redesign-theme` and clears `qt-dark-palette`; other panels unchanged in this phase. |

**Known for later:** the Help dialog's links are blue in the dark theme (Phase 6); the Effects window now uses the normal dialog frame (it gains minimise/maximise buttons) so its title bar follows the theme (7b6701878a).

## Phase 2: review and audit fixes (2026-11-10)
Evidence: `spike-results\p2-fix\` (`before\`, `after\` from `probe.py`/`probe2.py`; `edge\fix_edge.py` + `fix_edge.log` for audit items A-G; `baseline-dark\`, `baseline-light\`, `names.txt`: 9 unnamed).

### Manual test steps
- At 125 % scaling: menu titles, sidebar labels and the page title keep their relative sizes (13/13/26 px × 1.25); caption buttons are 58 px wide.
- Start VLC: Home is open and active, no focus ring; Space plays/pauses; Tab reaches "Open media".
- Play a video, click Home, click Home again (or the cone): the video is back. Ctrl+L, Ctrl+L: the video is back.
- F11: menus stay, window buttons hide; `f` then Esc while F11 is on: menus come back.
- No access-key underlines until Alt is pressed; then menus and menu bar show them.
- Minimal view (Ctrl+H), Alt+Tab away and back: the menus don't toggle (not reproduced automatically: Windows delivered no Alt release to VLC in either build).
- Light theme: active sidebar label #9a4800, 4.8:1.
- Explorer drag over the library, the video and the title bar: the drop overlay appears, the drop plays (only the window centre was automated).

### Edge cases (rows added by the audit)
| Case | Result | Notes |
|---|---|---|
| Quarter snap on a 1080p work area | **fixed** | client 1000×510 (`edge\d-quarter.png`). |
| Maximised stock ini | **fixed** | zoomed, client = work area (`edge\c-old-ini-maximised-screen.png`). |
| Leaving video fullscreen by end of media | **fixed** | back at y 150 like vlc-pkg-d (was 188). |
| Docked playlist toggled across the rail breakpoint / minimal view | **fixed** | widths stable over 10 toggles; minimal keeps its height. From 1600 px the window returns at 1400 px with the same stack width (both widths fit the stored stack size; the smaller is taken). |
| `TaskbarButtonCreated` twice | **fixed** | list and connections once, buttons re-added per message, no ThumbBar errors. |
| Toast over the subtitle it announces | **fixed** | `edge\d03-srt-toast.png`. |

### Edge cases (`redesign/docs/EDGE_CASES.md`), Phase 2
Evidence: `D:\Projects\VLC\spike-results\p2-edge\` (audit on the merged build, `edge.log`), `...\p2-fix\` (after the fixes: `after\`, `edge\fix_edge.log`), lane evidence `...\p2a\`, `p2b\`, `p2c\`. Not committed. Machine: one 1920×1080 monitor at 125 %, taskbar at the bottom.

| Row | Result | Evidence or reason |
|---|---|---|
| Minimum size | **fixed** | 800 px wide; height is the 480 token or half the work area, whichever is smaller, so quarter snaps fit (deviation from "800 × 600", see below). Clamped to the screen's work area. |
| Maximised; restore after maximise; Win+↑/↓; title-bar double-click | **pass** | The maximised client ends at the work-area bottom, so the taskbar stays visible (`p2-edge\w01b`). Restore returns the exact rectangle. |
| Snapped half / quarter; snap layouts | **pass** / **fixed** | Half 958×1019. Quarter was clamped to 600 px high; now 510 (fix commit 309ff877a4). The snap-layouts flyout appears over the maximise button (`p2a\02-snap-flyout.png`). |
| Alt+Space | **pass** | The system menu opens; Esc closes it. |
| DPI change, monitor drag, multi-monitor fullscreen | **deferred** | One monitor only. Metrics now scale with the logical DPI through `Theme::px()` (3e6992cd95). 150/200 % untested. |
| Windows 10 | **deferred** | No Windows 10 machine. The native caption fallback is implemented but not run. |
| Menu bar hidden/shown, minimal view (Ctrl+H ×5), `--qt-minimal-view` | **pass** | The window rectangle is identical each cycle, idle and with video. Alt reveals the menus; after Alt+Tab the flag clears (fix). |
| Fullscreen with and without the FSC; F11 | **pass** / **fixed** | With the FSC off, keys still work; menu shortcuts fire once in every view. F11 hid the menus after the merge; now it keeps them (309ff877a4). The window came back 38 px lower after end-of-media fullscreen; fixed. |
| Docked vs detached playlist | **pass** / **fixed** | Ctrl+L opens and hides the separate window when undocked. Docked toggles made the window shrink (1300 → 1012 px over 20 toggles) and lose 28 px in minimal view; both fixed, widths stable over 10 toggles. |
| Old `vlc-qt-interface.ini` (normal, off-screen, maximised) | **pass** / **fixed** | Normal and off-screen restore on screen. A maximised stock ini restored as a fake maximise; now truly maximised. |
| Systray on/off, start minimised, pause on minimise | **pass** | Tray icon follows the option; nothing shows when starting minimised; minimising paused playback. |
| Taskbar thumbnail buttons | **pass** / **fixed** | Present; the task-bar list was created again on each `TaskbarButtonCreated` (a leak); now created once. |
| `-I skins2` | **pass** | Skin windows open and play. |
| Keyboard: tab order, visible focus, Esc order, typing in a field | **pass** (partial tab order) | Focus is visible; typing "f m" in a field triggers nothing; Esc closes the menu before leaving fullscreen. Tab cycles only Open media → Home → Preferences: the deck controls were never focusable in stock VLC; Phase 3 makes them focusable. |
| Screen reader names | **pass** (no regression) | 9 unnamed controls, as at baseline; all new title-bar and sidebar buttons are named. |
| Rapid toggling 20× (Ctrl+H, Ctrl+L, F11, pages) | **pass** after the fix | GDI/USER handles stable; the Ctrl+L width drift is fixed (above). |
| Drag and drop (files over library and video, `.srt`, URL) | **pass** | The overlay hides on leave and drop; the `.srt` drop shows its toast, now lifted above the subtitle line (fix); a URL drop enqueues. Drops onto the title bar weren't tested. Shift = enqueue isn't implemented (decision D2). |
| Closing during playback, with a toast, with the drop overlay | **pass** | Exit code 0 within 0.3 s each. |
| Animations off | **pass** | The toast and drop target don't animate when Windows animations are off, but still show and hold 2.4 s (lane C test; the setting was restored after the test). |

**Deviations recorded:** minimum height 480 px instead of 600, so Windows quarter snaps fit on 1080p screens; light-theme accent text `#9a4800` instead of `#B35300` (4.79:1 on the active fill); no "hold Shift to add" hint on the drop target (D2).
**Not Phase 2:** Ctrl+C (Open Capture Device) freezes the UI for over 90 s while probing devices, also in the stock build (`vlc-pkg-d`), so this predates the redesign.

## Phase 3: review fixes (2026-11-10)

Evidence: `D:\Projects\VLC\spike-results\p3-fix\` (scripts `p3fix.py`, `audit_queue.py`, logs `dark-log.txt`, `queue-log.txt`).

### Manual test steps
1. Speed: open the speed popover, drag its slider or press Slower/Faster: the deck label shows the exact rate (e.g. 0.70×), no preset is checked; Reset (1×) returns to 1.00× and checks 1.00×.
2. Speed popover open, then Tools > Customize Interface > Close: the popover closes with no warning in `-vv` (its button was deleted).
3. View > Minimal Interface is unchecked on a library page with the now-playing bar, checked after Ctrl+H, also in the right-click popup of the video.
4. Advanced Controls off, Ctrl+H, Shift+L twice: A–B shows accent after leaving minimal view; Shift+L once more clears it.
5. Mini player up, `qt-auto-raise` = video, add a video: the mini player comes forward, the main window stays hidden. F in the mini player: the mini player goes, the video is full screen; Esc; View > Mini Player is unchecked.
6. Immersive layout, video playing: Tab from the window puts the keys on the bar's first control (visible focus); Tab moves along the screen order; Space toggles play; Esc gives the keys back. Hovering or clicking the bar never takes them.
7. Ctrl+L / Ctrl+E: the deck's playlist / effects button shows open (accent glyph, fill) while the panel / dialog is up, also after closing them with their own close button.
8. Width 860–1280 px with Advanced Controls on: nothing clips; stop, loop, random, speed, mini player and full screen drop out (they stay in the menus) and come back when the window widens or the expert row goes.
9. Aspect badge: pick 16:9 from its menu, then press A (hotkey): the badge follows.
10. Focus the now-playing bar's mute or audio mode's Library pill with Tab and press Space: play/pause toggles, the button does nothing; Enter activates it.
11. Toast: drop a short-named .srt: the full name shows (no ellipsis) at 100 % and 125 % scaling.

### Deviations
- The deck's centre status label of the prototype is not built (not in DESIGN_SPEC).
- Segoe UI has no 500 weight: playlist row titles ask for QFont::Medium and Windows renders its nearest face.
- `qt_spectrum` shows in Preferences > Audio > Filters: VLC 3 has no flag to hide a module there (comment in `qt.cpp`).
- While the immersive bar has the keys, Qt shortcuts of the main window's menus (Ctrl+L...) wait until Esc; VLC hotkeys still work.
- Mini player restore button over a cyan frame looks teal: it is the black 0.55 scrim token over the picture, as designed.

### Audit rows without a code change
- F (immersive bar muted at 100 %): Windows keeps the app's audio session mute across runs (mmdevice reports it at start). A session muted with M starts the next fresh-profile session muted in every volume widget; M again clears it (`p3-fix/queue-log.txt`, `F-*.png`). The widgets follow the real state.
- H (handle growth): 100 playlist-panel toggles: GDI 60 → 69 on the first (the panel is built), flat to 100, back to 59. Mini player: 60 → 68 on the first cycle (the window is built and kept), flat to 10; longer runs lost the window to the automation, so cycles 11-100 are a manual step (open/close the mini player 100 times, Task Manager GDI objects stay flat).

### Edge cases (`redesign/docs/EDGE_CASES.md`), Phase 3
Evidence: `D:\Projects\VLC\spike-results\p3-edge\` (audit on the build before the fixes, `log.txt`), `...\p3-fix\` (after the fixes: `dark-*`, `light-*`, `queue-log.txt`, baselines), lane evidence `p3-1\` to `p3-4\`. Not committed.

| Row | Result | Evidence or reason |
|---|---|---|
| Nothing loaded (idle) | **pass** | Seek and tracks disabled; labels `--:--`; no division by zero (the seek wheel guard was added in lane 1). |
| Live streams, unknown length | **fixed** | The seek stayed enabled because `can-seek` was read before the demuxer set it; it's now re-read, and also cleared on stop. "Live" label; no negative time (`p3-fix` A). |
| Very short and very long media; chapters | **pass** | A 0.6 s clip ends cleanly; 10 h shows `10:00:00`; chapter gaps and the chapter tooltip appear. |
| Audio-only, video-only, no art, huge art, transparent art | **pass** | All display; audio-only opens audio mode with the spectrum. |
| No tracks, 20+ tracks, tracks added mid-playback | **pass** | "No tracks"; 3 audio + 20 subtitle tracks scroll; a dropped `.srt` shows a toast (full text after fix E) and appears as a selected track. |
| Speed extremes | **pass** / **fixed** | 0.25×, 4.00× and 1.30× labels, no preset ticked. The fine speed slider had been removed by the new popover; restored under the presets. |
| Volume 0/100/125, `qt-max-volume` 200/300, mute → unmute | **pass** / **fixed** | Tick and boost scale with the maximum; unmute restores the level. The boost colour now covers only the part above 100 %. A "muted at start" report was Windows remembering the app's mute between runs, not a widget bug. |
| Buffering that never finishes; unreachable URL | **pass** | The ring or loading sweep shows; the error dialog appears; quitting during buffering exits cleanly. |
| Aspect ratios, rotated video, Unicode/emoji/long names | **pass** | 4:3, 21:9, 1:1 and rotated display correctly; no crash on long or emoji names. |
| Saved toolbar strings from stock 3.0; empty and corrupt strings; editor round trip | **pass** / **fixed** | They load unchanged. The stock disc buttons were unnamed; they're named now (0 unnamed). The editor lists and saves the two new buttons. |
| Immersive layout; FSC on/off in video fullscreen | **pass** / **fixed** | Only one bar shows in fullscreen. The immersive bar wasn't reachable by keyboard; Tab now moves focus into it, and Esc or idle gives it back. |
| Docked vs detached playlist; XS drawer | **pass** / **fixed** | The detached window still works. The drawer wasn't reachable while playing: the deck's minimum width kept the window at 1125 px. Optional deck items now drop when space runs out (`p3-fix` 8/C). |
| Mini player | **fixed** | Auto-raise re-showed the hidden main window, and F went fullscreen behind the mini player. Both now respect it; the View menu check stays correct. |
| Minimal view and fullscreen with the new deck | **pass** / **fixed** | The "Minimal Interface" check was wrong while the now-playing bar showed; fixed. |
| Keyboard only: tab order, Space, Esc, arrows in popovers | **fixed** / **pass** | Space activated whichever button had focus (mute, Library); one filter now sends Space to play/pause from every button. Tab order now follows the screen. Esc closes a popover before leaving fullscreen. Shift+L (A–B) works with the deck hidden. Main-window Tab order is a manual step: the video window keeps keyboard focus during automation. |
| Screen reader names | **fixed** | 0 unnamed controls (was 9 at baseline). |
| Rapid clicks and open/close 30–100× | **pass** | Play/pause spam ends playing. The panel and mini player take about 9 GDI handles once when first built, then stay flat (panel over 100 toggles; mini player over 10 automated cycles, the rest is a manual step). |
| Closing with a popover, the mini player or buffering | **pass** | Exit code 0 each time. |
| `qt_spectrum` never saved | **pass** | After saving Effects and Preferences, `audio-filter=equalizer` is saved with no `qt_spectrum`. It still appears in the advanced Preferences filter list (VLC 3 can't hide a submodule there; documented in `qt.cpp`). |
| 10,000-item playlist | **deferred** (pre-existing) | Loading freezes the interface for about 45 s; stock VLC freezes for about 40 s on the same load. The cause is in the shared playlist model's per-item updates, which predate the redesign. Scrolling and filtering the loaded list are fast. |

**Decisions recorded (owner to confirm):** the DVD menu buttons leave the default deck; remaining time is shown by default; resume and the tracks popover's details come from stream info; the paused badge resumes on click; the docked playlist is a right-side panel; no status label in the deck centre (it's in the prototype, not the spec).

## Phase 4: review fixes (2026-11-10)

Evidence: `D:\Projects\VLC\spike-results\p4-fix\` (scripts in `scripts\`: `t1_quit.py`, `t_home.py`, `t_empty.py`, `t5_ini.py`, `t2_selector.py`, `t_pages.py`; screenshots and `*.txt` logs). Not committed.

### Manual test steps
1. Quit with an offline share in the recents: a recent `\192.0.2.1\share\a.mp4` (or any unreachable server), open Home, quit at once: VLC exits in under a second (was 19 s; `t1_quit.py`).
2. Continue watching: play a file of 60 s or more to its middle, stop, click its card on Home: it resumes at the saved time without the resume question. Stop, then Play (or double-click it in the playlist): it starts at 0, or asks as `qt-continue` says.
3. Network page > Podcasts first, then (playlist undocked) Ctrl+L and pick Podcasts in the playlist window's tree: the subscriptions are listed.
4. Network page with a UPnP/DLNA server: open the server, switch the server off while its list is shown: the page goes back to the tiles, no crash. With the keyboard on the second server tile, a server appearing or leaving keeps the focus on the tile at that index.
5. Use the same profile with stock VLC 3, play something there, then start this build: Home shows "—" for lengths and dates instead of another file's (they come back as files are played again).
6. First run: Home, Videos, Music and Network show no deck and no now-playing bar; play anything and the bar shows on library pages. Ctrl+H, the hotkeys and Tools > Customize Interface still work there.
7. Empty Home at 1018x519 and 1280x800: one dashed box (the library pages' empty state), no scroll bar, both buttons visible; hover them: "Add a folder to the playlist and play it (Ctrl+F)", "Open media (Ctrl+Shift+O)". With `--no-qt-recentplay` the note about the setting shows.
8. Home search (top right): typing filters the cards and the table by name or path; no match shows "No results".
9. Home at 1920/1280/1024/800 px with a recent played today on a 12-hour clock: the When column shows the whole "Today, 10:52 AM".
10. Network page: Streams reads Open network stream, Icecast directory, Podcasts, and Tab follows that order.
11. Videos grid at 1280 px: the right edge of the last card column lines up with the search field's right edge.
12. Tab to a primary button (Add a folder): its border shows in both themes.
13. Videos: open folder A, back, folder B, back, A again before A's listing came in: A's items are listed once.

14. At 1600 px, Home, Videos, Home, Music, Network, Home: the window stays 1600 px and the sidebar stays full (`t_drift.py`; was 1400 px with a rail).
15. Network > Icecast directory: the header says "Loading..." with an empty list until the stations come; an empty list says "No results" after about 10 s.

### Deferred
- Quit while the Icecast directory loads takes up to the download time (10-17 s in 4 of 5 runs, `ice-after.txt`, `ice-quit.log`): `modules/lua/services_discovery.c:287` runs the script's `main()` with cancellation off and `Close()` joins it (`:264-265`), so the core waits for the whole download and parse. Stock VLC does the same from its selector. Outside `modules/gui/qt`; the Qt interface has already finished at that point.

### Deviations
- Primary button focus uses `@tx@`, like the accent-filled play button, not `@focusRing@`: in the dark theme `@focusRing@` is the accent, the button's own fill, so the ring would not show.
- The network tile glyph's `+ 1` became exact centring arithmetic (`(TileIcon - TileGlyph) / 2`), not a token: it only made up for `QRect::center()` rounding.
- Home's search scrolls with the page (Home is one scroll area); on the other pages the header stays put.

### Edge cases (`redesign/docs/EDGE_CASES.md`), Phase 4
Evidence: `D:\Projects\VLC\spike-results\p4-edge\` (audit on `dc0c90c058`, before the fixes), `...\p4-fix\` (after the fixes), lane evidence `p4-1\`, `p4-2\`. Not committed.

| Row | Result | Evidence or reason |
|---|---|---|
| Empty library (no folder, missing folder, permission denied) | **pass** / **fixed** | "Scanning…" then the empty state; both buttons work. Home's empty state was cut off in short windows and differed from the other pages; now one shared component that fits (`p4-fix` 8/9). |
| A folder with 10,000+ files | **pass** | Worst UI stall 188 ms over 60 s; scrolling ≤ 211 ms; search 3 ms; quitting mid-scan exits cleanly. |
| Recents pointing at deleted files or offline shares | **pass** / **fixed** | Deleted files dimmed with "not found". An offline share no longer blocks quitting (18.8 s → 0.2 s, one never-deleted worker pool). |
| Unicode, emoji, very long paths | **pass** | Shown; a 343-character path elided in the middle; no crash. |
| Old config without recents lengths/dates; stock VLC sharing the ini | **pass** / **fixed** | "—" shown. If stock VLC reorders the list, the extra lists are ignored instead of being misaligned (`listForExtras`). |
| More than 30 recents, removal, `qt-recentplay` off, `qt-recentplay-filter` | **pass** | All four lists stay aligned; the off note shows; filtered entries hidden. |
| Resume from Continue watching; replay from the playlist; `qt-continue` 0/1/2 | **pass** / **fixed** | The card resumes. Replay used to jump back to the old resume time (`:start-time` left on the item); now a one-shot resume, replay starts at 0. |
| Folder browse/back, search, album → audio mode | **pass** | Search never changes the docked playlist; the album is appended and audio mode opens. |
| Window width on page switch | **fixed** | 1600 → 1400 px drift on Home → Videos → Home; now stable over 12 switches. |
| Network: discovery only on first visit; stream tiles; loading state | **pass** / **fixed** | UPnP/mDNS/SAP load on the first visit only. The Open network stream tile works. Lists now show "Loading…" until items arrive. |
| Windows Firewall prompt on the Network page | **known** | Loading UPnP makes Windows ask whether VLC may use the network, as stock VLC does when its UPnP entry is opened. Test runs pressed Cancel (never Allow); the test package may now have a block rule. |
| Quitting while the Icecast directory downloads | **deferred** (core) | 10–17 s quit in 4 of 5 runs: `modules/lua/services_discovery.c:287` runs the script with cancellation off and `Close()` waits for it (`:264-265`). Stock VLC behaves the same; the fix is outside `modules/gui/qt`. |
| UPnP servers appearing and disappearing; removable drives and discs | **deferred** | No server or hardware here. The crash risk when a shown server leaves (proxy reset mid-removal) is fixed by a queued connection, and focus restore on tile changes is fixed; both have manual steps. |
| Files added while the page is open | **stock limit** | VLC 3's media-folder discovery doesn't watch for changes. |
| Old playlist window's selector beside the library | **pass** / **fixed** | The library doesn't re-root the docked playlist. The selector's Podcasts entry was empty after the Network page loaded podcasts; fixed. |
| Rapid page switches and folder open/close (30–60×) | **pass** | GDI/USER handles stable; worst stall 26 ms. |

**Decisions recorded (owner to confirm):** P4-1 recents keep lengths and dates; P4-2 "Add a folder" adds the folder to the playlist; P4-3 album cards append and play; P4-4 Continue watching always resumes; P4-5 no Windows-shares tile (libdsm not in this build); P4-6 network discovery starts on the first visit to Network. Not added: a "Folders" sidebar section (the design shows custom folders, which VLC 3's media folders can't hold).

## Phase 5: review fixes, Preferences page and switch (2026-11-10)

Evidence: `D:\Projects\VLC\spike-results\p5-fixA\` (`verify.py`, `shots.py`, screenshots, `verify-1.json`, `verify-2.json`). Not committed.

### Manual test steps
1. Ctrl+P at 1600 px, dark and light: every section is cards of rows (name, one-line description from the option's long text, control on the right). Group boxes are cards with their titles; nothing of the old forms is missing except the interface preview images and separator lines.
2. Interface: "Look and feel" row with "Use native style" / "Use custom skin"; pick custom skin: the skin file row shows with its Browse button and the skins site link under it.
3. Switches: click one, the knob slides (150 ms; at once with Windows animations off) and "On"/"Off" beside it follows. Tab to one: an accent ring around the pill. Space toggles it. Untick "Integrate video in interface": "Resize interface to video size" greys out, name included.
4. Audio: tick "Always reset audio start level to": the slider is the accent slider (track and round knob).
5. Audio: change Output module: the Device and passthrough rows show and hide with the module.
6. Change one switch in each section, Save: `vlcrc` gets the same variable names as before (`qt-pause-minimized`, `audio-time-stretch`, `video-deco`, `video-title-show`, `input-fast-seek`, `qt-disable-volume-keys`).
7. Change a switch, press Esc on the page: it is discarded, as with Cancel, and the view Preferences was opened from comes back (see "Preferences: one sidebar").
8. View the Interface section, play a video full screen, Ctrl+P: the Preferences dialog opens; change "Pause playback when minimized", Save. Leave full screen, Ctrl+P: the page shows the new value; change an Audio option and Save on the page: `vlcrc` keeps the dialog's value.
8b. The same with the dialog's Reset: the page shows the reset values (Window decorations back on) and a page Save keeps them. Any other writer of `vlcrc` (Effects > Save) takes the same path.
8c. Mini player (deck button), Ctrl+P: the Preferences dialog opens (the main window is hidden). Other menu shortcuts (Ctrl+O, Ctrl+E...) also work from the mini player now.
9. Window under the M breakpoint, then wide again: the section list shows its labels one under the other (it overlapped before).

### Deferred
- Preferences > Audio, volume slider while "Always reset audio start level" is off (slider disabled): the knob is still an 18 px square in the toggleOff colour. Restating the groove and handle rules for `:disabled` (with and without `:horizontal`) changed only its colour, not its size or radius: Qt 5.6's stylesheet style seems to fall back to the base style's handle rect there. Needs Qt's `qstylesheetstyle.cpp` to trace; the enabled slider is themed.
- Effects > Save after ticking "Enable equalizer" did not rewrite `vlcrc` in this lane's build (time unchanged, `audio-filter` default), so the page rebuild after an Effects save could not be shown end to end. The watcher reacts to any rewrite of `vlcrc` (shown with the dialog's Save and Reset).

### Deviations
- Built panels are rebuilt whenever `vlcrc` is saved by anything else (watched folder, file time compared): edits pending on the page are dropped then (marked `shortcut:` in `prefs_page.cpp`).
- P5-5: edits on the page apply on Save (or are dropped by Cancel/Esc), not immediately as the reference's "Changes apply immediately" says: the panels keep the dialog's apply-all model, so a half-typed path or proxy is never written.
- The switch's knob is OnAccent (on) and Text2 (off), as in the prototype, not white.
- Group box titles stay above their cards (the design has one untitled card per section; VLC's forms have several groups).
- Rows keep the forms' order; two-column check boxes became one row each.
- Hotkeys keep the action table (search, list, double-click to assign) as one block; the wheel and volume-key options are rows. No keycap control.
- Selects and fields alone in a row are at least 240 px at every width (the prototype narrows them to 180 at XS).

### Edge cases (`redesign/docs/EDGE_CASES.md`), Phase 5
Evidence: `D:\Projects\VLC\spike-results\p5-edge\` (audit on the merged build before the review fixes), `...\p5-fixA\` and `...\p5-fixB\` (after the fixes), lane evidence `p5-1\` to `p5-3\`, `p5-int\fix-1\`, `fix-2\` (baselines after the fixes). Not committed.

| Row | Result | Evidence or reason |
|---|---|---|
| Preferences: Save, Cancel, Reset (with confirmation) | **pass** | Same variables as stock 3.0 except the planned `qt-dark-palette` → `qt-redesign-theme`. The registry key `HKCU\Software\VideoLAN` was absent before and after; `cleanLang` only opens it. |
| Simple ↔ all settings; the tree dialog's Save | **pass** | Show all settings opens the complete tree; its Save rewrites `vlcrc`. |
| Settings saved elsewhere while the page holds old values | **fixed** | The page used to write stale values back after a save in the fallback dialog, a Reset or the Effects sheet; it now rebuilds when `vlcrc` changes behind it (pending edits are then dropped, marked `shortcut:`). |
| Old stock `vlcrc` (`--config`), portable mode | **pass** | Values show and survive Save; only the portable folder is written; `%APPDATA%\vlc` untouched. |
| Pending edits across sections and page switches; Esc | **pass** | Kept until Save or Cancel (decision P5-5, confirmed by the owner: changes apply on Save). Back/Esc discard and return (owner decision 2026-11-10, "Preferences: one sidebar"). |
| `qt-advanced-pref`; Ctrl+P from fullscreen, minimal view, mini player | **pass** / **fixed** | The tree opens directly with `qt-advanced-pref`. Ctrl+P did nothing from the mini player; menu shortcuts now work there. |
| Reset with the simple panels never built (advanced mode) | **fixed** | `cleanLang()` went through a possibly NULL panel; now static. |
| Effects Save semantics vs stock | **pass** | Save only on the Audio/Video tabs; `equalizer-preset` and `audio-filter=equalizer` saved; sync never saved. |
| Equalizer chips, bands, "Custom", preamp | **fixed** | "Custom" never showed when a band moved (stock bug); fixed. The preamp row was missing from the redesigned tab; restored. |
| Every effects sub-panel reachable | **pass** | "More" lists all nine other panels; v4l2 stays a tab when present. |
| Effects sheet across breakpoints (dock ↔ XS drawer) | **fixed** | After being the XS drawer the sheet came back blank (and so did the docked playlist): it kept its frameless flag when docking back; fixed in both. |
| Sheet with fullscreen, library trips, playlist exclusivity | **pass** / **fixed** | Esc now closes the sheet before leaving fullscreen. The separate playlist window no longer closes the sheet; only the docked panel does. |
| Enter in the Effects sheet | **fixed** | Enter on a focused button closed the sheet; it now presses the button. |
| Open media: File / Disc / Network, recent streams, split menu, Ctrl+O native picker, XS | **pass** / **fixed** | Recent streams are a list under the URL field. "Show more options" never persisted (stock bug: saved after the dialog was hidden); fixed. Usable at XS. |
| Open media: Capture tab | **deferred** (pre-existing) | Hangs on this machine in stock 3.0 too (DirectShow device scan). |
| Error dialog: unreachable URL, Show log, Retry, "Hide future errors" | **fixed** | Retry was offered for every core error (snapshot, record…) and could restart playback; now only for an input that failed before playback, replaying that item. Enter retried instead of closing; now closes. The checkbox now follows `qt-error-dialogs` every time the dialog shows (stock bug: it started checked). |
| Media information Save Metadata; Go to time Enter/Esc; About | **pass** | Save Metadata writes the file; Go to time jumps on Enter, closes on Esc. |
| Closing VLC with each sheet, page or dialog open | **pass** | Exit code 0 in 0.2–0.3 s; `OpenDialog`, `Mediainfo`, `gototimedialog` saved. `EPanel/geometry` is only written when the sheet is a separate window (no main window). |
| Open/close each surface 50× | **pass** | No GDI growth after first use; the Preferences page grew USER handles by 4 over 49 cycles. |
| Accessible names | **fixed** | The network URL field and the Media information metadata fields were unnamed; now named. 0 unnamed in the names check. |
| Translations | **deferred** | No NLS in this build. |

**Known for Phase 6:** the disabled Preferences volume slider still draws a square knob; Hotkeys keeps its action table (no keycaps); the light URL focus ring now uses the contrast-safe colour; Alt+D is shared by "Disc" and "Capture Device" (stock, would change a translated string).
**Decisions recorded (owner to confirm unless noted):** P5-1 the Effects sheet docks beside the video (floats at XS); P5-2 sync steps of 50 ms; P5-3 Retry replays the failed item; P5-4 prototype rows with no VLC option dropped; P5-5 Preferences changes apply on Save — **confirmed by the owner (2026-11-10)**.

## Preferences: one sidebar (design update, 2026-11-10)
DESIGN_SPEC 8, SCREEN_INVENTORY 2.5.P1–2.5.P6, PLAN-DETAILED 10. Branch `redesign/prefs-sidebar`.

### What changed
- The sidebar is a stack of two pages: library navigation | preferences navigation (back row 32 px with arrow_back and "Back to library"/"Back to player", the "Preferences" heading 22/600 at −0.01em, the 7 sections as 36 px sidebar items with 20 px icons). The active section has the accent tint, accTx text and a 3 px accent bar on its leading edge (inset 9, radius 2), painted from tokens. Below 1200 px: back arrow and section icons with tooltips, no heading. RTL: the back arrow is mirrored and the bar moves to the right edge.
- The page swaps when Preferences becomes the stack's current widget (every entry path), and the sidebar remembers the view it left. Leaving restores the library nav with the item of the page returned to.
- The Preferences page has no section list, rail or resize code any more; the sidebar drives `showSection` (the page keeps the current section). The section name is the page title (26/600, −0.01em); the panels' own "… Settings" titles and Advanced's duplicate title are hidden.
- Back and Esc: back to the remembered view (library page, player, audio mode), dropping unsaved edits as Cancel does. A video that ended meanwhile goes to Home. Esc is in `handleKeyPress` after the Effects sheet and before minimal view; menus, pop-ups and dialogs take it first.
- Ctrl+P in minimal view opens the Simple Preferences dialog, as in full screen and the mini player.
- Tab: back row → sections (one stop, arrows move and switch) → content → Cancel → Save. Root cause of a split Tab chain found and fixed: each combo box's pop-up list was in the order list, `setTabOrder` refuses widgets of another window, and the chain went on from there, so Cancel/Save landed after the first card (this was already in the Phase 5 build).
- Tokens: `Size::SidebarBack*`, `SidebarTitlePad*`, `SidebarSectionGap`, `SidebarBar*`, `Type::NavTitle`, `Type::TitleTracking` (mirrored in `design/tokens.json` and `design/v3/redesign_tokens.hpp`). Removed: the `prefsList`/`prefsSections` QSS, its variables and `Prefs::List*`/`RailW`/`Item*`/`TitleBelow`.

### Owner decisions (2026-11-10)
Save / Cancel stay; "Changes apply immediately" is not added. Back and Esc discard unsaved edits and return to the previous view. Ctrl+P in minimal view opens the classic dialog.

### Deviations
- No "Changes apply immediately" line (owner decision).
- The content still ends in Cancel / Save, and the now-playing bar shows under Preferences during playback, as before.
- Tab enters the section group on its first item, not the checked one (Qt's exclusive-group behaviour, same as the library nav); arrows then move.
- Ctrl+P in the separate (undocked) playlist window does nothing: that window doesn't carry the main window's shortcuts. Unchanged by this work.

### Evidence (`D:\Projects\VLC\spike-results\prefs-sidebar\`, not committed)
Desktop 1920×1080 at 125 %: "100 %" is the native scale, "150 %" adds `QT_SCALE_FACTOR=1.5`; widths are physical window widths (narrowest window: 1018 px native, 1518 px at 150 %).
- Before/after: `before-P1-dark-1280.png`, `before-P3-dark-1280-audio.png`, `before-P5-dark-1024.png` / `after-P1-dark-1280.png`, `after-P3-dark-1280-audio.png`, `after-P5-dark-1024.png`.
- 2.5.P1/P3/P5/P6: `{dark,light}-{100,150}-{1920,1280,1024,800}-{P1,P3-audio}.png` (32 frames); library nav and Open media hidden, the clicked section checked in every frame.
- 2.5.P2: `P2-*.png`, `behave-player.log`: Tools › Preferences from the player says "Back to player"; playback keeps running through Preferences (time 4 → 8 → 12 → 14 s) and a paused video stays paused; Esc from audio mode returns to it; a video stopped while in Preferences → Esc → Home.
- 2.5.P4: `P4-*.png`, `behave-dropdown.log`: the first Esc closes the Output module drop-down only, the second goes back.
- Back/Esc discard: an edit then Back or Esc leaves vlcrc unchanged and the switch at its old value; Save writes it.
- Fast switching (21 clicks), UIA (back row and 7 radio buttons named, the current one selected; 0 unnamed in Preferences; `harness.py names` 0 unnamed), Tab order, rail tooltips, minimal view → "Simple Preferences" dialog, playlist window: `behave-misc.log`, `tabprobe-final.log`, `P5-tooltip-*.png`.
- RTL and a long section name: a throwaway build (not committed) with a test-only env switch, because VLC passes no Qt arguments on Windows and Qt 5.6 ignores LANG: `rtl-*.png`, `long-label-*.png` (ellipsis, no clipping).

### Manual test steps
1. Library page → Ctrl+P: sidebar shows "Back to library", Preferences and 7 sections; Open media and the library nav are gone. Click Audio: accent bar, title "Audio".
2. Play a video → Tools › Preferences: "Back to player"; Esc: the video, still playing. Repeat while paused: still paused.
3. Open the Output module drop-down, Esc, Esc: first closes the list, second goes back.
4. Change a switch, Back: reopen, the switch is unchanged. Change it, Save: it sticks.
5. Narrow the window below 1200 px: back arrow and icons only, tooltips "Back to library (Esc)" and section names.
6. Ctrl+H, Ctrl+P: the Simple Preferences dialog opens.
7. Library page, Ctrl+P: the current section has the focus. Tab to a switch, Space: it flips. Tab to Save, Space (or Enter): saved. Esc: back, and the next Space is play/pause. Alt+S opens the Tools menu (Save has no mnemonic).
8. Play an audio file, Tab to the deck's Mute, Space: play/pause (the now-playing bar's Mute the same). Tab to the sidebar's Open media, Space: the Open Media dialog.
9. Ctrl+P, then start an audio-only file: Preferences stays. Ctrl+H in Preferences: back to the previous view, in minimal view.
10. Play audio, Ctrl+P ("Back to player"), stop: the label turns to "Back to library" and Esc goes Home. Same from a stopped video or the idle cone.
11. Window under 800 px, Ctrl+P, Ctrl+L (drawer), click a section, Esc: the drawer closes, Preferences stays; Esc again goes back.
12. Focus a section, End / Home: Advanced / Interface. Light theme: the active section's bar is the dark accent text colour.

### Review fixes (2026-11-10)
Accessibility audit, design review and code review of the change above. Evidence: `D:\Projects\VLC\spike-results\prefs-sidebar-fix\` (`repro.py`, `before.log` on the reviewed build, `after.log` on the fixed one; not committed). Note: pywinauto's `send_keys` drops a plain `' '`; Space must be sent as `{SPACE}`.

| Finding | Root cause | Fix |
|---|---|---|
| Space never toggled a control in Preferences | `ButtonKeys` (`main_interface.cpp`, from 276186aeea) sent Space on every focused button of the main window to play/pause | Only buttons inside `AbstractController` (deck, immersive, FSC), `NowPlayingBar` or `MiniPlayer` pass Space on; Enter still clicks everywhere (cca7deaeb8) |
| Alt+S did not save | "&Save" clashed with "Tool&s" in the menu bar, so Alt+S cycled focus | Save uses the existing "Save" string, no mnemonic (d975fbf294) |
| Focus placement, Tab stops | Nothing set focus on entry or Back; the main window was a `StrongFocus` Tab stop; the panels' scroll area was put in the Tab chain | Focus on the checked section on entry, on the window after Back/Esc; window `ClickFocus`; scroll area `NoFocus` (68c06ac75c) |
| Light marker 1.78:1 | Bar painted in `Accent` in both themes | `AccentText` in light (deae4b2eb9) |
| Audio start leaves Preferences | The audio-mode check used `isLibraryPage()`, which includes Preferences | Preferences is skipped (e042faef8e) |
| Minimal view strands the page | Minimal view hides the sidebar holding the sections | `toggleMinimalView(true)` leaves Preferences as Back does (e042faef8e) |
| Back label/target | Label from "was it a library page", target fixed only for an ended video | `MainInterface::backTarget()` (player view with nothing to show → Home) drives both, relabelled on input/vout changes (68c06ac75c) |
| Small | — | Panel-title null check (68c06ac75c); Esc closes the XS drawer first; Home/End in the sections; the update-days box named by its option (bd39a96422); one `setBackLabel()` for text, name and "(Esc)" tooltip (68c06ac75c) |

Results (`after.log`): Space flips a switch (1→0) and presses Back; keyboard-only round trip writes `qt-fs-controller=0` and Esc returns with the focus on the window; Alt+S opens Tools; Tab from Save → Back → sections, Shift+Tab from Save walks the content to the sections with no window stop; audio start keeps Preferences, Esc → Home; Ctrl+H leaves Preferences into minimal view; audio stopped in Preferences relabels to "Back to library" and Esc → Home; drawer closes on the first Esc, Preferences on the second; End/Home → Advanced/Interface; spinner named "Number of days between two update checks"; Phase 3: Space on the deck's Mute and Next and the bar's Mute pauses, on Open media opens the dialog; light bar pixel (154, 72, 0), dark (255, 138, 31).

**Deferred (pre-existing, not Preferences):** when the video view goes away (Ctrl+P from a playing video, or just `stop`), Qt loses keyboard focus for good: for an instant Windows activates the next app's window (seen: VS Code), and the focus widget stays empty though VLC is foreground again (throwaway `focusChanged`/`GetGUIThreadInfo` log, `focusdbg*.py`, `focusdbg*-vlc.log`). So from the player, the section is focused and then loses it; keys still reach the window. Needs a trace of the video widget / vout window activation in Phase 6.

## Phase 6: polish (2026-11-10 to 2026-11-11)
Branch `redesign/phase-6` from `redesign/phase-5` (c36cf50573). Six survey lanes (playback screens, library/settings screens, accessibility, code sweep, translations/RTL, performance) produced the fix list; fix lanes a–h, wave 2, r1–r9 and two alignment passes followed, each reproduced first and re-verified after. Evidence: `D:\Projects\VLC\spike-results\p6-*` (not committed).

### Owner decisions
- P6-1 Player and audio mode hide the sidebar; a header row (back arrow, title, meta) sits over the video, as in the renders.
- P6-2 Light theme: progress, switch and boost fills use the darker accent; control outlines darker (≥ 3:1). Dark fills unchanged.
- P6-3 Our drawn caption buttons are hidden from screen readers; Windows' own set is read.
- P6-4 The 14 new source files are listed in `po/POTFILES.in`.
- P6-5 In the normal layout the header hides with the mouse cursor during video playback.
- P6-6 When the window moves to a monitor with another scale, the theme is re-applied at that scale.
- P6-7 `qt-video-autoresize` is off by default (the window keeps its size when a video starts).
- P6-8 Dark immersive glass 0.88 (no-blur fallback, like light).
- P6-9 The stock on-video text is suppressed only for messages a toast already shows (snapshot, subtitle added).
- P6-10 The mouse wheel changes the volume only over the video, the deck and the Now Playing bar.
- P6-11 Esc leaves fullscreen at once, also after Tab moved the keys into the fullscreen controller.
- Go to time keeps the stock Reset button; Media information stays editable (stock features).

### What changed (by area)
- Focus: only the video widget is a native window (`WA_DontCreateNativeAncestors`, `AA_DontCreateNativeWidgetSiblings`), so Tab and screen readers work after media opens.
- Window: library pages and Preferences never resize the window; docked panels never push it past the work area; the XS minimum is reachable with video (expert row hides first); the resume panel grows the window once and gives back exactly that; Ctrl+H restores the pre-minimal width.
- Player: header over the video (P6-1, P6-5); subtitles lift above the immersive bar and the toast follows; buffering ring for slow streams over the video's black; aspect badge shows the picture's ratio; tracks popover one tick per column.
- Keyboard and screen readers: accessible activation (toggled) for sidebar, sections, tracks button, Open media tiles (tab list, arrows, only the checked tile is a Tab stop); deck buttons describe their shortcut; seek bars read as "x of y"; Effects sliders are real sliders (checkable group box accessible cache); no unnamed controls on any surface.
- Theme: per-theme AccentFill / ControlLine; destructive and dim text contrast; tab focus ring; round opaque knobs; text centred on the capital height (`Theme::textNudge`); rail items keep a fixed square; menu shortcuts on the label's baseline; per-monitor scale with pixel fonts and rescaled pages; focus-ring width from a token.
- Dialogs: close-only frames; Go to time and About restyled; error dialog read-only details, focus on Retry; Effects tabs fit (narrow drawer moves More beside close), EQ scrolls; Open media Tab order tiles → panel → buttons.
- Library: Home updates the playing row in place (no rebuild); recent lengths and paths; no invisible Tab stops.
- Performance: spectrum idles while covered or minimised; reduced motion honoured by the seek loading bounce, art fade and snow.
- Translations: new sources in `po/POTFILES.in`; tooltips "%1 (%2)" translatable with localized key names; locale decimal separators.

### Deviations
- Effects tab and Preferences section UIA "Select" does nothing (Qt 5.6 `accSelect` is a stub); Invoke works.
- Moving the window to another monitor during playback can leave it taller (pre-existing; resizing to Windows' suggested rect would change behaviour).
- High contrast keeps system point fonts, so text may clip after a monitor move (`shortcut:` in `Theme::setScreen`).
- Focus ring and painted line widths are not scaled per monitor (token says unscaled).
- "Display preview" for snapshots (`snapshot-preview`) is shown but ignored: the toast replaces it (P6-9).
- The fullscreen controller is now reachable with Tab (stock: not a Tab stop); Esc still leaves fullscreen at once (owner decision P6-11).
- 100 % and monitor-move results come from the two-monitor runs before the owner's second screen was disconnected. The later per-monitor fixes (column widths, dialog minimums, rescale state on objects, `Theme::pt` fonts, following `windowHandle()->screen()`) were only exercised with a scale-change test hook, never on a real second monitor, and nothing after that was run on a true 100 % desktop (`QT_SCALE_FACTOR=0.8` breaks stock 3.0 too, so it can't stand in).
- Narrator was never run: screen-reader results come from UI Automation (names, roles, values, Invoke) only.
- Not run on Windows: animations off, high contrast at runtime, RTL, a monitor unplug.
- The harness `baseline` states `03-playlist` and `04-effects` don't show the panel at the default size (it opens as the XS drawer window, which the capture misses).
- A Windows Firewall prompt ("allow VLC media player") appeared once during testing; it was cancelled, so no rule allows VLC. Tests only listen on 127.0.0.1.
- The mouse wheel changes the volume only over the video, the deck and the Now Playing bar (owner decision P6-10).
- RTL layout could not be run (needs a Windows setting); mirrored by code reading only.

### Deferred (pre-existing, stock)
- Open media Capture: the DirectShow device scan blocks forever on this machine (dump: dshow → devenum → FrameServerMonitorClient RPC wait).
- Alt+D shared by Disc and Capture Device (a translated string).
- 10,000-item playlist load (~45 s, stock ~40 s).
- Translations: this build has no NLS (`build.sh -l` needed).

### Manual test steps
1. Play a video, press Tab: focus moves through the deck; Shift+Tab from Pause reaches "Back to library", then wraps to the deck's end.
2. Leave the mouse on the video for 10 s: the header stays hidden; a 1-px move brings it back; pause shows it.
3. Ctrl+Shift+O, Shift+Tab to the File tile, Right: Disc is selected (no hang); Capture is never reached by Shift+Tab.
4. Home → Videos → Music → Network → Ctrl+P → Back at 1280×800: the window size never changes.
5. Move the window to a monitor with another scale and back: text, icons and rows grow together and come back identical; paused time stays.
6. Effects at 800×600: tabs show full labels, all 10 bands reachable by scrolling.
7. Full screen, Tab (keys move into the controller), Esc: full screen is left at once. With Esc remapped (e.g. `--key-play-pause=Esc`), the remapped action runs once instead.

### Edge cases (`redesign/docs/EDGE_CASES.md`), Phase 6
Evidence: `D:\Projects\VLC\spike-results\p6-edge\` (runtime sessions), `p6-va\`, `p6-vb\`, `p6-vc\`, `p6-v2a\`, `p6-v3a\`, `p6-v3b\`, `p6-design\`, `p6-final\` and each fix lane's folder. Not committed.

| Row | Result | Evidence or reason |
|---|---|---|
| 800×600 minimum, maximised, snaps | **fixed** | With video the window reached only 882 logical px; the expert row hides first and the extra 80 px are gone. |
| DPI change while running, monitors with different scales | **fixed** | P6-6: the theme is re-applied at the new scale (pixel fonts, rescaled pages, caption cut per monitor dpi, column widths and dialog minimums kept). Two-monitor runs before the second screen was disconnected; later fixes with a test hook. |
| Light/dark switch, high contrast | **pass** / **deferred** | Theme switch with Help, About and pop-ups open passes. High contrast is still read at start only (`shortcut:`). |
| Animation effects off | **pass by code** / **not tested** | Every animation reads the setting (seek bounce, art fade, snow, spectrum, header). Running it needs a Windows setting. |
| Menu bar / minimal view / fullscreen ± controller | **fixed** | Ctrl+H restores width and sidebar; no header in fullscreen or minimal view; no invisible Tab stops in fullscreen; the controller is reachable with Tab. |
| Playlist docked / detached / XS drawer; no width drift | **fixed** | Docked panels never push the window past the work area; a small video keeps the panel docked; the resume panel no longer grows the window on every replay. |
| Toolbar strings, editor round-trip | **pass** | `fitWidth` only shows or hides; strings untouched; rebuilt toolbars get the current position. |
| `-I skins2`, `--qt-minimal-view` | **pass** | Effects window close-only; no header in minimal view; reopening the Qt interface is not possible in stock. |
| Long strings, RTL, CJK | **deferred** | RTL needs a Windows setting; mirrored by code only. Effects tabs elide with tooltips. |
| Keyboard only | **fixed** | Tab works after media opens (native-window fix); Open media tiles are a tab list; Shift+Tab wraps through the header back button without loops in every layout. |
| Space on a focusable button = play/pause | **pass** | Including the header back button (earlier failures were a test tool dropping spaces). |
| Narrator names and states | **fixed** (UI Automation; Narrator not run) | 0 unnamed controls on every surface; sliders, tiles, tracks button, seek bars ("x of y") and deck shortcuts exposed; duplicate caption buttons hidden (P6-3). UIA Select stays a Qt 5.6 stub. |
| Toast must not cover the subtitle it announces | **fixed** | The toast follows the immersive lift. |
| Subtitle position hotkeys while lifted; vout reuse | **pass** | Offset kept after the bar sleeps; no creep across items. |
| Two video outputs (clone) | **deferred** | No embedded vout in that mode, so the lift does not apply. |
| Buffering forever / unreachable URL | **fixed** | The ring shows for slow streams over the video's black; unreachable URLs show the error dialog with focus on Retry. |
| Aspect ratios | **fixed** | The badge shows the picture's ratio (16:9, also for 640×360). |
| Home → Videos → Home, Preferences: no size change | **fixed** | Library pages and Preferences never resize the window. |
| Recents length while playing | **fixed** | Updated in place, no page rebuild (focus kept). |
| Prefs Save/Cancel/Reset; stop after Preferences | **pass** / **fixed** | Stopping a video after Preferences now goes Home; the docked playlist hides while Preferences shows. |
| Open media: arrow keys, Capture | **fixed** / **deferred** | Arrow keys no longer reach Capture by accident; Capture itself still blocks in the DirectShow scan (stock). |
| Closing during playback, 50× open/close | **pass** | Build before 8084378e09 (that commit only changes fullscreen Esc), 50 cycles each (Preferences, Effects docked and XS, Open media, playlist, Media info, Go to time, About): handles, GDI and USER flat. The docked Effects sheet's private bytes rise 1.5 MB by cycle 25 then level off over 150 cycles (heap churn from resizing the video area; stock's separate Effects window doesn't resize the video). Exit code 0 in 0.2–0.6 s with each surface open; with a modal dialog (Open media, About) the main window ignores close, as in stock. |
| Overlays over the video after the native-window change | **pass** | Docked and XS panels, fullscreen controller, minimal view, mini player, audio mode, resize, dark and light. |
| Mouse wheel over panels | **fixed** | The wheel over the Effects sheet or playlist no longer changes the volume. |

### Performance on the final build
Evidence: `D:\Projects\VLC\spike-results\p6-perf-final\` (not committed). CPU is % of one core; A/B interleaved with stock (round 0 a warm-up, medians of 5). The 720p difference is within noise (stock rounds ran on a busier machine). Leak cycles and resize settle ran on the build before 8084378e09.

| Metric | Redesign | Stock |
|---|---|---|
| Startup to painted window | 0.376 s | 0.381 s |
| Home idle | 0.7 % | 0.55 % |
| 720p, docked deck | 5.9 % | 7.2 % |
| Audio, spectrum visible (single pass) | 3.1 % | 1.6 % (cone) |
| Audio, covered / minimised (single pass, machine 26–39 % busy) | 2.3 % / 2.3 % | 2.2 % / 1.2 % |
| Header cursor check, cursor resting on the video | no measurable cost | — |
| Resize settle (median / worst) | 7 / 11 ms | — |

The spectrum costs about 1.5 % of a core more than stock's cone while visible. Minimised audio is one noisy sample; re-run interleaved before treating it as a regression.

## Bug audit and fixes (2026-11-19, branch `redesign/bugfix`)

A full audit of `redesign/spectrum-smooth` (code read by area, plus a compile of the Qt plugin with `-O2 -Wshadow -Wnull-dereference -Wlogical-op -Wduplicated-cond -Wmaybe-uninitialized -Wformat=2`) found 63 issues; a review of the fixes found 13 more. All are fixed except where noted. The audit table with every root cause is `redesign/.local/bug-audit-2026-11-19.md`; live evidence is `redesign/.local/bugfix-evidence/` (not committed). Evidence folders `spike-results\` and `showcase\` cited in earlier sections were deleted on 2026-11-19 to free disk space.

**Compiler:** the merged branch builds with no new warning at the default flags or the strict set above on any changed line.

### Root causes of the main fixes
| Area | Bug | Root cause | Fix |
|---|---|---|---|
| Playlist | Filter, close panel: Next skipped items | The filter runs `playlist_LiveSearchUpdate`, which disables non-matches in the core, and closing kept it | A user close clears it; a hide for fullscreen, Effects, Preferences or a dock switch keeps it |
| Playlist | Ctrl+K did nothing docked | It focused the old hidden playlist widget's search | Opens the panel and focuses its filter (not in fullscreen, minimal view, Effects, Preferences) |
| Playlist | Files dropped on the panel played | The panel accepted no drops; the window's drop plays | Panel drops enqueue, like stock (owner decision) |
| Overlays | Buffering overlay showed `user:password` | It painted the raw URI | Shows `scheme://host[:port]/path` built as the core builds item names |
| Overlays | "Buffering 0%" for `vlc://pause`; drawers covered at XS | Buffering didn't need a track; only the header re-raised drawers | Shown while opening or with a track; every overlay re-raises the drawers when shown |
| Network | Ungrouped SAP stream tile never played; blank page on no results | Tiles always opened as folders; no no-results state on tiles | Streams play; "No results" with Clear search |
| Preferences | Two Preferences dialogs from the mini player overwrote each other | A new dialog per Ctrl+P while the main window is hidden | One dialog, raised |
| Hotkeys | A→B on hard-coded Shift+L | A `QShortcut` on a fixed key | `key-atob` option (Shift+L by default) listed and editable in Hotkeys (owner decision) |
| Window | Deck/playlist over fullscreen video after a scale change | Toolbar rebuild called `setMinimalView` in fullscreen | Keeps the fullscreen view |
| Window | Auto-hide taskbar never appeared over maximised VLC | The maximised client rect covered the monitor | 2 px left free on auto-hide edges of the window's new monitor |
| Window | Play bar cropped after the mini player | Size maths used `isVisible()` of a hidden window | `isVisibleTo()`, size applied on restore |
| Now playing | Radio showed the station, not the song | Title read from the item, not `input-title-format` | Same name as stock |
| Now playing | Huge art froze the UI; seek drag flooded seeks | Three full-size decodes on the GUI thread; no seek limit | One scaled decode shared; one seek per 150 ms |
| Deck | Volume clipped with a stock layout + Advanced Controls | Fitting treated the deck as one row | Measured and dropped per row, each row's own spacing |
| Thumbnails | Slow loading; minimise restarted them; quit could hang | `cancel()` left queued jobs; hide cancelled on minimise; killed probes waited 30 s | Queue cleared; spontaneous hides ignored; bounded quit; one decoder thread per probe; cache in local AppData (portable folder in portable mode) |
| Theme | Focus ring missing after keyboard focus | Only Tab and arrows counted as keyboard input | Shortcut keys, Home/End/PageUp/PageDown and the window a key opened count |
| Stock bugs | Saved playlist size never restored; toolbar editor rewrote settings on close | `playlistSize` read without its group; `FSCToolbar` vs `FSCtoolbar` | Keys fixed |

### Live verification (test package built from the branch)
| Check | Result |
|---|---|
| Filter "gamma", close panel, Next | **pass**: plays beta (stock order); field empty on reopen |
| Filter kept through Effects open/close | **pass** |
| Ctrl+K docked / in fullscreen | **pass** / **pass** (no panel beside the video) |
| `http://alice:Secret123@…` buffering overlay | **pass**: `http://10.255.255.1/movie.mp4`, no credentials in any accessible name |
| `vlc://pause:20` | **pass**: no buffering overlay |
| Network search with no match | **pass**: "No results", field named "Search network" |
| Ctrl+P twice from the mini player | **pass**: one Preferences window |
| Hotkeys lists A→B (Shift+L); Shift+L toggles A→B | **pass** |
| Stock layout + Advanced Controls, narrow window | **pass**: volume visible, More present, no stray separator |
| Mini player, new video, restore | **pass**: deck not cropped |
| Ctrl+Shift+O focus ring / mouse-opened | **pass**: ring / no ring |
| Portable thumbnails cache location | **pass**: `portable\thumbnails`, nothing in local or roaming AppData |
| Pause badge, Effects, Preferences, playlist, Esc, quit | **pass**: exit code 0 |

### Manual test steps
1. Auto-hide taskbar: turn it on, maximise VLC, move the pointer to the taskbar edge: it slides in. Repeat after Win+Shift+Arrow to a second monitor.
2. Two monitors with different scales, `qt-fullscreen-screennumber` on the other one: fullscreen video shows no deck or playlist.
3. Internet radio (ICY): the bar shows the current song.
4. Anamorphic DVD rip in Videos: 16:9 card.
5. OneDrive online-only video in Videos: not downloaded, placeholder card.

### Deferred
- Rotated phone videos keep sideways thumbnails (orientation isn't in the probe's log); a frame written before the aspect line is read stays squeezed.
- Release zips have no `plugins.dat` (the cross build skips `vlc-cache-gen`; needs `extras/package/win32/package.mak`). The fast rebuild loop now refreshes it.
- After a filter/sort, the other playlist view keeps its folder but loses selection and expansion.
- A toolbar profile the user named "Default" is replaced by the built-in Default.
- Unconfirmed: Ctrl+K pressed in video fullscreen may open the panel once fullscreen ends.
- `harness.py baseline` waits for a window resize that the redesign no longer does (library pages keep their size), and `shot.ps1` can't capture overlay windows.

### Second pass (2026-11-19): edge cases, open items, reviews
- **Edge-case audit** of every changed area against `redesign/docs/EDGE_CASES.md`: two failures fixed (the Effects sheet closing a filtered playlist left the filter active; a user toolbar profile named "Default" was deleted). Seven new rows added to `EDGE_CASES.md`.
- **Open items fixed:** rotated MP4/MOV thumbnails (the turn is read from the file's `tkhd` matrix with a bounded parser, since VLC 3 logs no orientation); the aspect correction no longer depends on log timing; the other playlist view keeps its selection and expanded folders after a filter or sort; the `.7z`/installer packages ship a `plugins.dat` built through wine (zips leave it out: unzipped DOS times never match); `harness.py baseline` waits for playback; `shot.ps1 -Overlays` captures overlay windows only when no other app covers them.
- **Second review:** six more fixed (recent media off: the frame cache is wiped at every start again; a stale built-in "Default" saved by earlier builds is dropped; one box budget for the MP4 parse; the buffering badge never shows user info even for MRLs that don't parse; A→B key read under the config lock; zips without `plugins.dat`).
- **Crash at start (found by the live run, fixed before merge):** the now-playing seek bar was disabled in its constructor before its seek timer existed, and the new `changeEvent` stopped that timer. Every package rebuild now gets a start/play/quit smoke run before any other test.
- **Live run findings fixed:** "Show more options" ignored a screen reader's toggle (connected to `clicked`); the speed popover lost its tick for 1.5×/1.75× (the input quantises the rate to 1000/rate); popover rows now expose their checked state; the Open media size drifted and couldn't shrink after a restore (saved as shown now, minimum computed without the options); Ctrl+K brings a detached playlist forward; the toolbar editor's profile buttons have names.

| Live check (final package) | Result |
|---|---|
| Rotated MP4 card | **pass**: portrait frame (276×480) |
| Effects with a filtered playlist, Next | **pass**: next item in order |
| User "Default" toolbar profile; stale built-in Default | **pass** / **pass** |
| Pending seek across a track change | **pass**: new item starts at 0 |
| Drawers and badge vs another app in front | **pass**: stay below it |
| Speed popover 2.00×, 1.50×, 1.75×, 0.75× (tick and checked state) | **pass** |
| Open media size: tick, restart, untick, resize, old ini | **pass** (by mouse and by screen-reader toggle) |
| Ctrl+K with a detached playlist | **pass** |
| Buffering badge: `u:p@`, spaces, IPv6 | **pass** |
| Recent media off: cache wiped at start | **pass** |
| Baseline (7 states) and sweep (fullscreen, minimal view, mini player, Effects, Preferences, playlist, quit) | **pass**: exit code 0 |

Popover arrow keys, rechecked: **pass**, not a bug. From 1.00×, Down Down moves the highlight to 1.50× and Enter chooses it (the rate became 1.50×). The earlier check asked UI Automation for the focused element, which names the main window because a Qt pop-up is never the active native window, and pressed Space, which does not choose a row in a list (Enter does). Whether Narrator reads each row as the highlight moves stays in the Narrator manual step.

`.7z` `plugins.dat` and `libaribcam_plugin.dll`: **fixed**. Root cause: the build image's wine 11 (`/opt/wine-stable`) has no `winscard.dll`, which the plugin imports, so the cache generator could not load it. The package rule now builds `extras/package/win32/winscard-stub.c` (the six smart-card functions and `g_rgSCardT1Pci`, all unused by the cache generator) into the wine prefix only. Checked: `make package-win-common` printed "generated", `plugins.dat` lists the plugin, the package holds no `winscard.dll`, and the package copied to Windows with its file times loaded the cache with no stale entries.

Still open: auto-hide taskbar, two monitors, OneDrive and Narrator checks remain manual steps.

Setup installer (2026-11-19): `make -C win64 package-win32-exe` in the build image builds `win64/vlc-3.0.25-win64.exe` (41.7 MB, NSIS; it also fetches and builds the stock ActiveX plugin). It contains the stripped Qt plugin and `libaribcam_plugin.dll`, and no `winscard.dll`. It installs to the official VLC folder, replacing an installed VLC; settings in `%APPDATA%\vlc` are kept.

Resume bar Continue, then arrow keys (2026-11-27): **fixed**. Steps: open a file with a saved position, click Continue, press Left/Right. The arrows walked Previous, Stop, Next with a focus ring and never reached the player. Root cause: Continue was a plain push button, so the click gave it keyboard focus, and hiding the panel handed that focus to Pause; arrow keys on a focused button move between buttons. Continue now takes focus only from Tab, as the deck buttons do. After the fix the window keeps the focus, the arrows seek and change the volume with no ring, and Alt+C still resumes at the saved time (`redesign/.local/bugfix-evidence/round7/c5.py`, `c6.py`).

## Round 8 audit

| Finding | Cause | Fix | Retest |
|---|---|---|---|
| R1-1 Resume panel growth kept after fullscreen / maximise | `hideResumePanel()` skipped the shrink while fullscreen or maximised but still zeroed the growth, so the restored normal size kept the 36 px | The growth is kept while fullscreen or maximised and `changeEvent()` gives it back when the window returns to normal | **fixed**: `round8/fix-R1-1/r1.py` drift 0 after F/Esc and maximise/restore (was 36); `r1b.py` normal timeout, Esc before the timeout and a second resume all end at 816x488 |
| R1-2 Home flashes for one frame between a video and the next audio item | Logged: the new input closes the old vout once it knows it has no video track, so `releaseVideoSlot()` runs with the next input open, its audio-mode check pending and 0 video tracks, and restored the page from before the video (Home); audio mode came only at PLAYING_S | `releaseVideoSlot()` goes straight to audio mode when the next input has no video track and the page it would restore is one the audio-mode check would replace (cone, or a library page not being browsed) | **fixed**: `round8/fix-R1-2/s6_flash.py` 12 of 12 transitions (6 video to audio) with no Home frame (before: 1 of 7); `s5_switch.py` goes video, one torn repaint frame, audio page; video to video and audio to video unchanged |
| R1-3 Effects sheet stays docked beside Preferences and squeezes it | The Preferences lambda on the stack's `currentChanged` hid only the docked playlist; the sheet docks in the same layout and was never hidden | The same lambda hides the sheet when Preferences becomes current and shows it again on the way out (`b_effectsAside`; cleared when the user opens or closes the sheet meanwhile) | **fixed** for an open sheet: `round8/fix-R1-3/r3.py` at 1300x800, Ctrl+E then Ctrl+P: no sheet, one scroll bar, Audio fits (`r3-prefs-audio.png`); Esc goes back with the sheet open again (`r3-after-esc.png`); the playlist still steps aside and returns. **Open, owner decision:** Ctrl+E pressed while Preferences shows still docks the sheet beside it. Should it do nothing there (as Ctrl+K), or leave Preferences (which drops unsaved changes)? |
| R1-4 Boss key leaves the mini player on screen | `setBoss()` paused and hid only the main window, which the mini player had already hidden; it was not updated when the mini player came | `setBoss()` closes the mini player first (as any other way back does, so the video returns to the window and View > Mini Player unchecks), then hides or minimises the window as before | **fixed**: `round8/fix-R1-4/r4.py` with `--key-intf-boss=Ctrl+Shift+b`, mini player on, boss key: before, paused with the mini player still visible (`r4-before.log`); after, paused with no visible VLC window (`r4-after.log`). Manual step: restore from the tray icon after the boss key shows the main window with the video (not driven here: the script's raw `ShowWindow` bypasses Qt, so `r4-back.png` is blank and proves nothing) |
| R1-5 Open player on the bar after a video ended opened audio mode | `showNowPlaying()` (the bar's expand) chose the video only while a video output exists and fell back to audio mode for everything else, including a video that had ended | With no input, it looks at the playlist's current item (the one the bar still shows): if that item has a video track it opens the player page (the cone and the stopped deck), as the prototype's `expand` goes to the player for a video; an audio item still opens audio mode | **fixed**: `round8/fix-R1-5/r5.py`: before, the ended video opened audio mode with "Now playing" and `--:--` (`r5-before.log`); after, the player page (`r5-test-720p.png`); an ended mp3 still opens audio mode (`r5-alpha.png`) |
| R1-6 Esc on the Effects sheet left the focus on the deck's Effects button, so the arrows walked the deck | The Esc handler always focused the visible `effectsButton`, however the sheet was opened; closing with the X or Ctrl+E let Qt pass the focus from the sheet on to the next deck button | `showEvent()` remembers the focus from before the sheet opened and `hideEvent()` gives it back when the focus is inside the sheet (to the main window when that widget is gone or hidden), for Esc, X and Ctrl+E alike; the `effectsButton` object name and lookup are gone | **fixed**: `round8/fix-R1-6/f6.py`: Ctrl+E/Esc, mouse/Esc and Save then X now leave the focus on the window, Right seeks (+10 s) and Up raises the volume (256 to 269), no ring (`A-esc.png`, `C-x.png`; before: `f6-before.log`); Tab to the button, Ctrl+E, Esc still returns to the button (`D-esc.png`); `f6xs.py`: XS drawer Esc and X, and Ctrl+E twice docked, the same |
| R1-7 Effects Equalizer and Video tabs scrolled 22 px with every control in view | Logged: the sub-pages' `QTabWidget` hides its tab bar, but Qt 5.6 still adds the hidden bar (31 px) to its size hints (only an auto-hidden bar is left out), so the Equalizer page asked 536 px for a 514 px viewport (505 without the bar) | `SheetPages`, the sub-pages' tab widget, leaves the hidden bar out of `sizeHint()` and `minimumSizeHint()` | **fixed**: `round8/fix-R1-7/f7.py` at 1300x800: no scroll bar on Equalizer, Video or Synchronization (before: Equalizer and Video, `f7-debug.log`), none at 1920x1040; `f7more.py`: none of the nine More pages scrolls at 1300x800; at the XS drawer (900x800) the Equalizer still scrolls, for real content: its five chip rows put 2 Pass at y=664 under the viewport's 661 (`f7xs.py`, `xs-scrolled.png`) |
| R1-8 Effects Video tab: slider columns and group insets did not line up | Each filter group of the stock Essential page has a grid of its own, sized to its own label width and without the Image adjust value column; and every sub-page kept its layout's default 9 px margins inside the sheet's own body padding | The Essential page's groups share one label width and one value column (`ExtVideo`); `asPages()` drops the sub-pages' layout margins, so their groups sit on the content edge of the Equalizer and Synchronization tabs | **fixed**: `round8/fix-R1-8/f8.py` at 1300x800: all eight sliders now run 997 to 1258 (before: start 1006, 982, 985, 995 and end 1249 or 1296, `f8-before.log`), groups start at x=921 like the Equalizer's toggle (before 930); `f8more.py`: the nine More pages still fit with no scroll bar and sit on the same edge, except Advanced audio, whose pitch shifter keeps its own inner margin (unchanged) |
| R1-9 Effects drawer at XS: Synchronization titles and descriptions wrapped word by word | Each sync row (`cardRow()`) keeps its text and control side by side at every width; in the 340 px XS drawer the steppers' fixed width (two buttons and a spin box sized for `+000.000 s`) left the text a 73 px column | `SyncControls::setStacked()`, called from `ExtendedDialog::setBreakpoint()`, turns each row top to bottom at XS with the control left-aligned under its text, and back beside it above XS | **fixed**: `round8/fix-R1-9/f9.py`: at 900x700 every title and description now has 264 px (one line each, the duration hint two), steppers under the text (`f9-after-w900.png`; before: 73 px, `f9-before.log`); back at 1300x800 the rows are side by side again with the same rects as before; a second XS pass stacks again. The XS page still scrolls at 700 px height, for real content |
| R1-10 Arrowing down the rail onto the Preferences gear lost the keyboard focus | Qt's exclusive-group arrow keys click the next button and then focus it: the gear's click opens Preferences and swaps the rail for the sections, so Qt's focus landed on the gear in the hidden rail (focus on the window, no ring; Up from there clicked Network) | `Sidebar::setCurrentWidget()` makes the checked section the gear's focus proxy while Preferences shows (none otherwise), so Qt's focus on the gear lands on that section, as with Ctrl+P | **fixed**: `round8/fix-R1-10/repro.py`: Home, Down x3, Down now opens Preferences with the ring on Interface (`after-gear.png`; before: focus on the window, `before.log`); Down/Up walk the sections, Tab enters the page, Esc goes back, Down from Network opens it again; Ctrl+P and a mouse click on the gear still focus Interface |
| R1-11 Preferences content stretched to the window's width (Advanced card 2235 px wide maximised); `Prefs::ContentMaxW` (720) was unused | `PrefsPage` gave the stack, its scroll areas' content and the button bar the whole right column, with no maximum width, where the prototype holds the page in a `max-width:720px` column | The panels' scroll content, the Advanced page and the Cancel/Save bar take `Prefs::ContentMaxW` as their maximum width (left-aligned); the scroll bars stay at the window's edge | **fixed**: `round8/fix-R1-11/repro.py`: maximised (2576 px) the Interface, Audio and Advanced cards now end at x=1014 with Save at 1012 (before: combos at 2254-2494, `before-max-*.png`); at 1300 px they end at 1034 (before 1266+), at 900 px (XS) the content is narrower than 720 and unchanged; Hotkeys (list and search) and Video checked at 900 px (`fix-R1-12/hotkeys.png`, `video.png`) |
| R1-12 Preferences > Audio: Device select 330x36 beside 240x32 (and 180) selects, three left edges | The stock `audioControl` macro gives the device combos a Preferred height, which stretched them to the row's height, and a field had only a minimum width, so Qt sized each combo to its longest item (the device names, and the output module list at XS) | `buildRow()` gives every row field a Fixed height; `fitField()` sizes a select to the column width (240, 180 at XS) or to its current value when that is longer (the prototype's `min-width` select), refitted when the value changes; the pop-up stays as wide as its items | **fixed**: `round8/fix-R1-11/repro.py`: Output module, HDMI/SPDIF, Device, Replay gain all 240x32 on one edge at 1300 px and maximised, 180x32 at 900 px (before: Device 330x36 at every width, Output 240 at XS); `fix-R1-12/popup.py`: the Device pop-up is 331 px with every name whole; choosing "LG HDR WFHD (HD Audio Driver for Display Audio)" widens that select to 330 px with the name whole at 1300 and 900 px (`device-long*.png`), dropped by Esc |
| R1-13 Making thumbnails on a cold cache kept the GUI thread 71-84 % busy on Home, with stalls up to about 100 ms | Timed: `readLog`, `start`, `finish` and the card paints together came to about 12 % of the thread, and the rest was kernel time (sys 1.95 s against user 0.16 s). Each probe's `--verbose=2` log (about 2,400 lines and 150-210 KB, mostly the vout's filter-chain format probes) came through a QProcess pipe that the GUI thread reads a line at a time. Sending the output to the null device brought the thread down to 3-6 %, and `closeReadChannel()` after the sar line did not help, because Qt 5.6 keeps reading the pipe anyway | The probe writes its log to a file next to its part file (`--file-logging --log-verbose=2 --logfile=<part>.log`), and its output goes to the null device. `readLog()` reads that file once the picture is written and takes only whole lines. The log is removed with the part file, and the start-up prune also clears logs left by a killed run | **fixed**: `round8/fix-R1-13/repro.py` cold, with 20 videos: 5-6 % in the first second and 0-2 % after, worst ping 57-85 ms in second 1 only, which is window start-up (the same as the warm run before the fix). Before: 71-81 % in seconds 1-2. All 20 frames show (`home-cold-rerun-a.png`), and no `.log` or part files are left behind. `stutter/s8_home.py` (`s8-after.log`): cold 3 %, then 0 %. `aspect.py`: an anamorphic 720x576 video (sar 64:45) still gets a 480x271 frame, so the sar is still read |
| R1-14 Home recents path text fell below 4.5:1 on a hovered row (light 3.99:1, dark 4.47:1) | `applyMissing()` always gives the path column Theme::Dim, which only just passes on the page and fails on the hover fill. Selected rows were not affected: measured, they draw the path in the selection colour (14.3:1 light, 13.3:1 dark) | The recents delegate draws the path in Theme::Mute on a hovered row, the same way the playlist and now-playing delegates do | **fixed**: `round8/fix-R1-14/repro.py`: hover is now 5.42:1 (light) and 5.97:1 (dark), up from 3.99 and 4.47. Rest is unchanged at 4.59 and 5.30, and selected at 14.29 and 13.28 |
| R1-15 Playlist panel list named "Playlist items Playlist items", and UIA reported the list, not the current row, as focused | Qt 5.6's list interface (`QAccessibleTable`) has three faults: it returns the accessible name for every text, and the Windows bridge appends the shortcut text to the name, so the name came out twice. It numbers its children across all of PLModel's columns, while QListView's focus and selection events number rows, so an arrow key's focus event pointed at row 0's duration cell (not focused), and Windows dropped it. It also has no focus child, so asking for the focus returned the list | The panel installs an accessible factory for `PlListView` that wraps Qt's interface: name and description only, one child per row (the shown column's cell), and the current row as the focus child; Qt's table interface is kept so model changes still reach its cell cache | **fixed**: `round8/fix-R1-15/repro.py`, `events.py`, `winevents.py`, `state.py`: Ctrl+L, Tab into the list and every arrow key now raise a UIA focus event for the row ("Test pattern", "Test tone"), and the focused element is that row (state focused, selected) inside a list named "Playlist items" (before: no events on arrows or Tab, the focused element was the list, `before*.log`). `neighbours.py`: the list has one child per row, Enter plays the row, Delete removes it, the filter narrows the children, and VLC exits with code 0. Not checked: Narrator by ear, and the playlist window's list view mode (same class, so the same interface) |
| R1-16 Tracks popover kept the previous item's tracks after a media change | The popover is built once from the input current at opening (its rows trigger `audio-es`/`spu-es` actions on that held input) and closed only with its anchor button, never on `inputChanged`, so after `next` it stayed open listing the video's tracks while the mp3 played, and a pick went to the finished input | `showTracksPopover()` closes the popover on `MainInputManager::inputChanged`; opening it again builds it from the new input | **fixed**: `round8/fix-R1-16/repro.py` (video then mp3, popover open, rc `next`): before, the same popup window stayed open with the video's rows (`before.log` output in the script, `before-2-after-next.png`); after, no popup after `next` and the deck button unchecked (`after-2-after-next.png`); reopening lists the mp3's Track 1 (Mono, MPEG Audio layer 3) and Esc closes it (`after-3-reopen.png`) |
| R2-1 Shift+L (A-B loop) with nothing playing raised the `p_this` assertion in `variables.c` | `InputManager::setAtoB()` read and set "time" on `p_mim->getInput()` with no input check, and both callers (the `key-atob` hotkey and the A-B toolbar action) reach it at idle or after stop | `setAtoB()` returns when `hasInput()` is false, so both callers are covered | **fixed**: `round8/fix-R2-1/r.py`: before, the Runtime Library assertion window opened on the first Shift+L at idle (`before.log`); after, no dialog at idle, after `stop` either, and A then B while playing still loops back to A (time 3 s after setting B at about 4 s), third press clears it (`after.log`, `after.png`) |
| R2-2 Main player seek bar was not a Tab stop | `SeekSlider` set `Qt::NoFocus` (stock VLC), and drew no focus ring and had no key handling | `Qt::TabFocus` (click still leaves the arrows to the hotkeys), steps of 1 % and 10 % as the mini player's bar, keys seek through `actionTriggered` to `sliderDragged`, and `paintEvent()` draws the theme focus ring | **fixed**: `round8/fix-R2-2/r.py`: before, 18 Tabs cycled the deck without Seek (`before.log`); after, Seek is the first Tab stop with the ring (`seek-focus.png`), Right seeks forward, PgDn back 10 %. `n.py`: a click on the bar seeks without taking focus, Right then is the 10 s jump hotkey; fullscreen Tab reaches Seek then Pause (`neighbours.log`) |
| R2-3 Keyboard focus landed on controls scrolled out of view (Home search field, Effects Video groups) | QScrollArea scrolls to a control only from its own `focusNextPrevChild()`, which runs only when Tab moves the focus inside the area; focus that came in from outside (the rail, the Effects tab bar, Close) was never scrolled into view | `Theme::eventFilter`, which already sees every focus change and knows whether it came from the keys, scrolls every QScrollArea around a control that gets the focus by Tab, a shortcut or the arrows (not a click, a window or a pop-up), showing the control's top when it is taller than the area. This covers every scroll area (Home, Effects, Preferences, Network) | **fixed**: `round8/fix-R2-3/r.py`: before, the second Search focus was at y 243 (page left on the recents) and the second Image adjust at y 120 with the viewport at about 380 (`before.log`); after, Search at y 313 both times (`after-home-search2.png`) and Image adjust at y 390 with its title in view both times (`after-fx-video.png`). Tabbing through Preferences still scrolls to each control (`fix-R2-4/after.log`, `after-prefs-button.png`). Not driven: a mouse click on a part-hidden control (the click reason is excluded) |
| R2-4 A focused outline button ("Open media..." on empty Home) drew a tight filled box around its label | Every keyboard-focused QPushButton also got Fusion's own focus frame (a translucent accent box on the label rect) inside the QSS `[keyFocus]` ring; it showed on the transparent outline button and was all but hidden on the filled ones | `outline: 0` on the base `QPushButton` rule, as the item views already have, so the QSS ring is the only focus indicator | **fixed**: `round8/fix-R2-4/r.py`: "Open media..." now shows only the 2 px ring with its padding (`after-openmedia-focus.png`; before: `a11y2/zoom-b11-openmedia-focus.png`); "Add a folder" and Preferences Save unchanged (`after-addfolder-focus.png`, `after-prefs-button.png`) |
| R2-5 Lists and trees other than the playlist read their name twice ("Recent media Recent media", "Tracks Tracks", "Hotkeys Hotkeys", "Audio track Audio track"...), and UIA kept the whole list as focused after an arrow key; the tracks popover's rows reported no selection | The R1-15 faults of Qt 5.6's item view interface (name returned for every text, so the bridge appended it as the shortcut; no focus child; list children numbered over all columns) were fixed only for `PlListView`, whose factory the playlist panel installed. The popover rows' check was a check state, which UIA does not expose for list items | The wrapper moved to `util/customwidgets.cpp` as `AccessibleFix`, installed for the whole application in `qt.cpp` (`installAccessibleFixes()`) and used for every QListView, QTreeView and QTableView (and their widget forms): name and description only, the current cell as the focus child (in a tree, the cell where the current one is drawn), one child per row in lists. The popover's active row is also selected through the selection model (the list still takes no selection from the user and the delegate draws none) | **fixed**: `round8/fix-R2-5/lists.py` (`after-lists-final.log`): Home recents Down, Down, Up focus "beta.mp3", "gamma.mp3", "beta.mp3" (before: the list, "Recent media Recent media", `before-lists.log`); audio-mode tracks and the Hotkeys tree focus the row on each arrow; "Selected files" and "Metadata" once; `popover.py`: Codec focuses "Stream 0 · Video"; `toggle.py`: the active track row is selected (legacy state 0x300016) and the selection follows Enter on Disable and back (`atrack` agrees). `fix-R1-15/repro.py` and `neighbours.py` still pass (playlist rows, Enter, Delete, filter, exit 0) |
| R2-6 Combo boxes were named "Theme: Down", "Position Down"..., and focused default buttons "Cancel Enter", "Add... Enter" | Qt 5.6's combo box interface answers Down and a default push button Enter as their shortcut text, and the Windows bridge appends the shortcut to the name | The same `AccessibleFix` wraps QComboBox and QPushButton: no shortcut text for a combo box, and a push button's own mnemonic only (the same text a non-default button already gave). `open.cpp`'s factory handles only its QToolButton tiles, so it does not meet this one | **fixed**: `round8/fix-R2-6/combos.py` (`after.log`): every combo in the seven Preferences sections has no " Down" and an empty AcceleratorKey ("Output module:", "Position", "Hardware-accelerated decoding", "Search in"); `fix-R2-5/lists.py`: "Add...", "Cancel Alt+C" (before "Add... Enter", "Cancel Enter"). The labels' own colons ("Menus language:", "Output module:") are left as they are |
| R2-7 XS playlist drawer: the first slide-in mostly skipped, and some frames showed a black strip at the drawer's right edge | Two causes. `PlaylistPanel::setOpen()` started the slide before `show()`, and the first show builds and polishes the drawer's window, which took longer than the 220 ms slide, so the first frame came after it ended. The drawer, a translucent tool window, was resized on every step of the slide, and Windows showed its previous picture at the new size, with a black strip, until it was painted again | `setOpen()` shows the panel, then slides. The drawer keeps its full size while it slides and the sheet (content, shadow, hairline) moves inside it, so each step is one repaint of a window of the same size; the docked panel is unchanged | **fixed**: `round8/fix-R2-7/slide.py`: before (`before.log`), a frame at 255 ms read width 0 between 240 and 290 (the black strip); after (`after.log`), three opens grow 215, 271, 288, 293 (first) and 158, 260, 278, 288, 292, 293 with no gap, frames clean (`frames/open0-10-+0216.png`). The first open still starts about 90 ms later than the others: the first paint of the new panel. `neighbours.py`: the Effects drawer at XS, Enter on a drawer row, docked at 1300 px, and a resize back to XS with the drawer open all look as before (`nb-*.png`) |
| R2-8 `--qt-minimal-view` on a profile with no saved geometry opened a 136 px wide window | The constructor passed `minimumSize()` as the restore default, and in minimal view that minimum is 80x0, so with no saved geometry the window fell back to the layout's 136 px hint | The default size is the normal view's minimum, computed before the minimal one is set; the minimum itself is unchanged | **fixed**: `round8/fix-R2-8/r.py`: before, 136x462 idle and while the 720p video played (`before.log`); after, 752x462 (the 816 px default less the rail) idle and playing (`after-playing.png`), Ctrl+H twice 816x568 then 816x462 as before; without the option the window still opens 816x488 and Ctrl+H still works (`normal.log`) |
| R2-9 Stopping a video that came after an audio track left audio mode up with the video's title | When the video came back, `showTab()` recorded audio mode as the page to return to, and `releaseVideoSlot()` had already replaced the pre-playback page with the cone when it switched to audio mode | `showTab()` never records audio mode as a way back (it shows an input, as Preferences is a detour), and `releaseVideoSlot()` keeps the page the playback started from when it goes straight to audio mode | **fixed**: `round8/fix-R2-9/r.py` (video, next, prev, stop): before, audio mode with "Test pattern" and `--:--` (`before.log`); after, Home (`after-3-stopped.png`); replay, next to the mp3 still opens audio mode, and stopping the mp3 keeps its audio mode as before; `mini.py` (the same with the mini player): restoring after the stop shows Home (`mini-restored.png`) |
| R2-10 A next item that is a video pulled the user out of Preferences or a browsed library page (and a drop onto Preferences gave a different page idle and playing) | `getVideoSlot()` always called `showVideo()` once the video widget was granted, without the checks audio mode makes (Preferences stays, a library page browsed during playback stays) | `getVideoSlot()` keeps Preferences and a library page with `b_browsing`, so the video plays in the now-playing bar's thumb (`placeVideo()`); minimal view (no bar) and full screen still take the video view. `backTarget()` maps a way back to audio mode onto the video when a video plays now, so Esc from Preferences never shows audio mode with a video item | **fixed**: `round8/fix-R2-10/r.py`: A (mp3 then video, Ctrl+P, next): before, the video view replaced Preferences (`before-A.log`); after, Preferences stays with the video in the bar's thumb (`after-A-2-next-video.png`) and Esc opens the video view; B (Go to library, next, next): Home stays with the video in the thumb (`after-B-3-next-video.png`), Open player opens the video; C (idle Preferences, a video opened as a drop does): Preferences stays, the same as while playing, Esc to Home with the bar; D: a video opened from Home still takes the view, `f` from a browsed library page goes full screen and back to the video view. **Open, owner decision:** should an explicit open or drop onto Preferences (or a browsed library page) show the video at once? Today it is treated as the playlist moving on |
| R2-12 Library pages with the now-playing bar: Tab went from the rail to the bar before the page | The bar was created before the library pages were added to the stack, and a widget added to a window joins the end of its focus chain, so the pages came after the bar | `createMainWidget()` creates the bar after adding the pages | **fixed**: `round8/fix-R2-12/r.py` (alpha.mp3 playing, Go to library): before, Open media, Home, Previous ... Open player, Search media library, the recents (`before.log`); after, Open media, Home, Search media library, the recents, then Previous, Next, Pause, Seek, Mute, Open player, and Shift+Tab the reverse (`after.log`); Preferences Tabs through its controls as before. Not changed: inside the bar Tab goes Previous, Next, Pause while Pause is drawn between them (`NowPlayingBar`, outside this batch) |
| R2-11 Switching from Preferences or a library page to the player flashed 1-3 broken frames | Traced, not fixed. The broken frames are native windows lagging the Qt switch: the video output's own child window (made by the win32 vout inside the Qt video window) keeps its old thumbnail size and place until the vout's `CommonManage()` polls the parent's client rect (`modules/video_output/win32/common.c`), and the native video window's newly uncovered area shows the old page's pixels until its own `WM_PAINT`. Tried in Qt: setting the native window's geometry before its `show()` in `VideoWidget::place()`, and a synchronous `repaint()` at the end of `showTab()`; neither changed the counts (paused, 3 runs each: Preferences to player 2/0/1 before and after, library to player 1/1/2 before and after, `round8/fix-R2-11/before.log`, `after.log`), so both were dropped | **deferred**: the fix belongs in the win32 video output (resize its window when the parent reports a new size, `vout_window_ReportSize`), outside `modules/gui/qt`, with a full build; or the Qt side hides the video window until the vout has resized, which needs a signal from the vout that 3.0.x does not send. Owner: is a change in `modules/video_output/win32` acceptable for this? |
| R2-13 Clicking a fullscreen controller control gave its Pause button the keys, so Right and Up walked the buttons | The controller is a plain tool window, so a click activated it and Qt gave the newly active window its first Tab stop (Seek or Pause); the overlay windows answer `WM_MOUSEACTIVATE` with `MA_NOACTIVATE`, the controller did not | `FullscreenControllerWidget::nativeEvent()` answers `WM_MOUSEACTIVATE` with `MA_NOACTIVATE`, as `OverlayWindow` does; Tab still gives it the keys (`takeFocus()` activates it) | **fixed**: `round8/fix-R2-13/r.py`: after a click on the controller's Pause, Space resumes, Right seeks (7 to 18 s) and Up raises the volume (256 to 269) with the main window foreground and no ring (`after-keys.png`); after a click on its volume slider, Right seeks (22 to 32 s), Up 330 to 346 (before: focus on Seek in the controller, no seek, no volume change, `before-keys.png`). Tab still focuses Seek in the controller and Esc gives the keys back (`after-tab.png`); `nb.py`: the speed popover opens from the controller and Esc closes it, a second Esc leaves full screen |
| R2-14 Fullscreen controller drawn at 80 % opacity, controls included, and hidden 0.9 s after the mouse stopped | The redesign paints its own translucent glass but kept stock `setWindowOpacity(qt-fs-opacity)` (default 0.8) on the whole window, and kept the vout's `mouse-hide-timeout` (1 s) as its idle time with a fade over the last half of it | `qt-fs-opacity` defaults to 1 (the option still dims the whole bar when set); the hide time is at least `Motion::ImmersiveIdle` (a longer `mouse-hide-timeout` still counts), and the fade is `ImmersiveFade` at the end of it (none with Windows animations off) | **fixed**: `round8/fix-R2-13/r.py`: the Play circle is (255,138,31) (before (255,158,25)-ish blend, icons and text washed by the video, `fix-R2-14/before-fsc.png` against `after-fsc.png`); the controller hides 2.39 s after the last poll-visible move (before 0.92 s). Not done: the design's 12 px slide down on hide (fade only, as the stock controller). Owner: users with `mouse-hide-timeout` under 2.5 s now get 2.5 s for the controller (the cursor still hides at their value) |
| R2-15 Every Preferences open blocked the window for 84-132 ms and showed a black video area for about 4 frames | `PrefsPage::cancel()` (Back, Cancel, Save, Esc) dropped every built SPrefsPanel, so each open built the panel again (constructor ~35 ms, `toRows()` ~25 ms, style polish ~30 ms, measured with timers) before the first paint | `cancel()` drops only the panels the user reached: an event filter on each panel's widgets marks the panel on mouse press, key press, wheel, focus-in or drop; the others stay and come back scrolled to the top. Save still drops them all; Reset and a save from elsewhere still rebuild all | `round8/fix-R2-15/repro.py` (video playing, Ctrl+P / Cancel x4): worst ping 119 ms on the first open (the first build), then 6.8, 5.9, 5.6 ms (was 105-108 ms every open). `r2_nav.py` copy: later player-to-prefs 0-1 in-between frames, ping max 0.3-1.0 ms. `cancel_check.py`: a clicked checkbox is back to its saved value after Cancel and reopen; an untouched reopen keeps every value |
| R2-16 Preferences > Audio: the "Always reset audio start level to" slider starts left of the select column | The row's controls are the stock zone (slider at its .ui minimum 140 px, read-only percentage field), then the On/Off label and switch; together they are wider than the 240 px field column, and only single fields are fitted to it (`fitField()`) | **deferred**: fitting the row into the column means a slider of about 85 px at 240 and almost none at XS (180), below the 140 px volume slider of the design. Owner question: shrink the slider to fit the column, keep it at 140 px past the column (as now), or move the slider and field onto their own line under the row name? | `round8/fix-R2-16/repro.py` at 1300x800: slider x=721-861, field 861-935, switch 968-1016, selects 776-1016 (55 px left of the column) |
| R2-17 Preferences > Input / Codecs: the x264 preset and tune combos shared one accessible name, profile and level too | Each pair shares one row label in `sprefs_input.ui`, and `buildRow()` names a field without its own name after its row | `SPrefsPanel` names the four fields "x264 preset", "x264 tuning", "x264 profile", "x264 level" (`buildRow()` keeps a name already set) | **fixed**: `round8/fix-R2-17/repro.py` (UIA): ComboBox "x264 preset", "x264 tuning", "x264 profile", Edit "x264 level", all distinct; the other fields keep their row names |
| R2-18 Open media: "Show more options" at 150 % pushed Play, Cancel and the checkbox below the screen | `OpenDialog::toggleAdvancedPanel()` grew the dialog by the frame's size hint from its current top-left, with nothing keeping it in the work area; at 150 % the dialog is 713 px tall and grows to 999 | The tick moves the dialog up first and grows it only by the room left in `availableGeometry()` | **fixed**: `round8/fix-R2-18/repro.py 1.5` (maximised, 2560x1032 work area): the dialog goes from y 145 to 25, Cancel ends at 1009 (before 1120, `repro-before-1.5.log`), and unticking and ticking again keeps it in place (`s1.5-file-more.png`) |
| R2-19 Open media got 6 px taller after a tick and untick on the Network tab, and the height was saved | The tick asked for height + frame hint (679), the layout with the frame needs 685 on that page and grew the dialog later, and the untick took back the hint (191) instead of the 197 px it had grown | The tick grows to at least the layout's minimum with the frame and remembers what it added (`i_advancedGrowth`); the untick takes back exactly that | **fixed**: `repro.py 1` at 100 %: File and Network tick 488 to 685 and untick back to 488 twice, reopen 542x488 (before 494 after the first untick, `repro-before-1.log`). File now ticks to 685 too (was 679, then grew on Network) |
| R2-20 Media information Codec and Statistics were still the stock trees | `InfoPanel` and `InputStatsPanel` were only recoloured in Phase 5: the stock help lines stayed above them, Statistics kept its expand triangles, indentation and split unit column, and the current-media window kept the stock "Current Media Information" title | Both trees keep their items (and so their keyboard and screen reader rows) and get `InfoCardDelegate` (`setupInfoCards()`): a top-level item is drawn as an overline heading, its children as the rows of a raised card with a hairline between them, key column at least 170 px (new `Dialogs::Info*` tokens, QSS role `infoCards`). The help lines became the trees' accessible descriptions; a statistic's unit follows its value ("509 blocks"); Input/Read comes first; the bitrate graph is a row of the Input card; one title "Media Information" | **fixed**: `round8/fix-R2-20/repro.py 1` and `2` with test-720p.mp4 and Ctrl+J: title "Media Information", Codec and Statistics as cards in both themes (`after-dark-Codec.png`, `after-light-Statistics.png`; before: `before-dark-*.png`); UIA still lists every key and value as tree items, Tab reaches the tree (ring shown) and Down walks the rows; General and Metadata unchanged. Not done: the focused row has no mark of its own (the stock tree had none either, selection is off) |
| R2-21 Now-playing bar and mini player: Tab went Previous, Next, Pause although Pause sits between them | Qt's Tab chain follows creation order, and `makeTransport()` created Previous and Next before the play button | `makeTransport()` creates Previous, Play, Next in screen order (one place, shared by the bar and the mini player) | **fixed**: `round8/fix-R2-21/r.py`: the bar goes Previous, Pause, Next (before Previous, Next, Pause, `before.log`); `b7.py` copy: the mini player goes Restore, Seek, Previous (x 2410), Pause (x 2448), Next (x 2490); Space, Esc and the rest of the chain unchanged (`b7-after.log`) |
| R2-22 The audio mode track list opened one row down, so row 1 was hidden when playback started on row 2 | `currentIndexChanged` scrolled the list while the audio page was still hidden, when the list still had its unlaid-out 100x30 size, so EnsureVisible put row 2 at the top and that offset stayed | The list scrolls to the current row only while visible; `AudioModePage::showEvent()` scrolls it to the current row when the page appears | **fixed**: `round8/fix-R2-22/r.py` (1300x800, 13 tracks): after `goto 2` rows start at y 272 with the list top at 271, row 1 shown (before 232, `before.log`); `goto 5` keeps the top; `goto 13` scrolls row 13 into view (`goto13.png`); `goto 1` at the top |
| R3-3 Audio mode's Display line showed "Artist - Title" elided, so the title was cut off and the artist showed twice | `AudioModePage::refresh()` used `NowPlayingInfo::title`, the `input-title-format` name ("$Z": artist - title), kept so radio shows the song; the meta line already carries the artist | `NowPlayingInfo::readItem()` also keeps `track`: the stream's now playing, else the item's title (its name without one); audio mode's Display line uses it. The bar and the mini player keep the stock name | **fixed**: `round8/fix-R3-3/r3_nofront.py` (cover-art mp3, UIA text): Display "Café Ünïcode — 日本語のタイトル…" with meta "Søren Ærø & … · Ålbum" (before "Søren Ærø & … - Café …", `r3-before-nofront.log`); tagged alpha.mp3 "Test tone" / "Harness" (before "Harness - Test tone"). Screenshot and a radio stream not checked: the desktop was locked |
| R3-1 Enter on the bar's "Open player" left focus on the hidden button; Right then moved focus to Seek | `setDeckVisible()` hides the bar before it shows the deck, Qt finds no visible Tab stop and the focus stays on the hidden button | Prepared, not committed: at the end of `setDeckVisible()`, a focus widget that is no longer visible hands the focus to the window (`round8/fix-R3-1/R3-1_R3-2-main_interface.patch`) | **deferred**: built, but the desktop was locked for the whole session, so `fix-R3-1/r1.py` (keys) could not run |
| R3-2 Space on audio mode's Library pill opened the library | cca7deaeb8 narrowed `inPlayerControls()` and left out `AudioModePage` | Prepared, not committed: `inPlayerControls()` counts `AudioModePage` (same patch as R3-1) | **deferred**: `fix-R3-2/r2.py` needs real keys; desktop locked |
| R3-4 Audio mode's Tracks could be re-rooted by the playlist window's source selector | `AudioModePage` used the shared `PLModel::getPLModel()`, which `StandardPLPanel::setRootItem()` rebuilds on the selected node | Prepared, not committed: its own `PLModel` on `p_playing`, as `PlaylistPanel` does (`round8/fix-R3-4/now_playing-R3-3_R3-4.patch`, the R3-4 hunks) | **deferred**: `fix-R3-4/r4.py` needs clicks and keys; desktop locked |
| R3-5 View > Advanced Controls disabled and unchecked in every state with the default deck | 82e5a78fff put the expert buttons into `MAIN_TB2_DEFAULT` and dropped the Advanced Controls row (39), so `isAdvancedWidgetAvailable()` is false and `ViewMenu()` disables the item (stock logic: no row, nothing to toggle) | None: owner decision needed. Either hide the item while the layout has no row 39 (keeps 82e5a78fff's always-visible expert buttons), or make it toggle the expert buttons in the deck (inventory 1.2.4, DESIGN_SPEC "expert on demand", undoes part of 82e5a78fff) | **deferred**: reproduced with `round8/fix-R3-5/repro.py` (`before.log`: enabled False at idle, playing, after a toggle attempt and at 1024x700) |
| R3-6 Playback, Audio and Video menus showed no key for hotkey-driven entries (Pause, Stop, Previous, Next, Record, Jump, Speed, Volume, Mute, Fullscreen, Snapshot) | Those entries are plain actions run by the hotkeys module, and only entries with a Qt shortcut (Ctrl+T...) had text in the shortcut column; `hotkeyText()` also gave "Shift+r" for letter keys with a modifier | `menus.cpp`: `keyed()` adds the entry's live `key-*` binding after a tab (display only, as the deck's More menu does); unbound keys leave the label bare. `hotkeyText()` upper-cases a single-letter key after a modifier ("Shift+R"), which also fixes the tooltips and the More menu | **fixed**: `round8/fix-R3-6/repro.py` (`before.log` / `after.log`): "Pause Space", "Stop S", "Previous P", "Next N", "Record Shift+R", "Jump Forward Alt+Right", "Increase Volume Ctrl+Up", "Mute M", "Fullscreen F", "Take Snapshot Shift+S". `neighbours.py`: with `--key-stop=Ctrl+Alt+k` the menu shows "Stop Ctrl+Alt+K", with `--key-vol-mute=Unset` a bare "Mute", and invoking Stop still stops. UIA names now carry the tab ("Pause\tSpace"), as the More menu's do. Screenshots not taken: the desktop was locked |
| R3-7 Errors dialog stayed under the playlist drawer shown after it, hiding Close | At XS the playlist (and Effects) drawer is a tool window owned by the main window, and Windows puts a window it shows on top of its owner's other windows, so the drawer covered the dialogs already open over that window; the Errors dialog was never touched again, so raising it in `errors.cpp` could not help | `SidePanel::setVisible()`: when the drawer appears it moves the owner's visible dialogs (`QDialog`) back above it, in their order, right under whatever was above it (never above another application, nothing activated); overlays stay under the drawer | **fixed**: `round8/fix-R3-7/repro2.py` (no keys: playlist seeded open, error at 1500 px, window narrowed to XS so the drawer shows): before, the drawer was above Errors (`before2.log`), after, Errors is above the drawer, also after a second wide/narrow pass (`after2.log`). Not re-run with Ctrl+L (`repro.py`) or screenshotted: the desktop was locked. Manual step: Errors open, Ctrl+L at 816 px, Close stays visible and clickable |
| R3-8 Errors dialog clipped a long MRL | The details label wraps at word boundaries only, and a %-encoded long file name is one word wider than the dialog, so the label grew past the scroll area (right edge 1636 vs window 1528) and the horizontal bar is off | `updateBody()` puts a zero-width space after every character of the MRL span, so it can break anywhere; the label's own menu is replaced by Copy / Select All that copy without those marks | **fixed**: `round8/fix-R3-8/repro.py`: label right edge 1497 inside the window, the whole name readable (`after-errors.png`; before `before-errors.png`); short MRL and two piled-up errors still read (`after-short.png`, `after-two.png`). A short MRL now breaks mid-word at the edge, as a terminal does. Copy without the marks not verified: clipboard and context menu unreachable on the locked desktop. Manual step: right-click the details, Select All, Copy, paste: the text has no zero-width spaces |
| R3-9 XS toast centred on the whole video ran under the open playlist drawer, its text cut at the drawer edge with no ellipsis | `Toast::fitText()` and `restingPos()` measured and centred on `OverlayHost::targetRect()`, the whole video area, ignoring the XS drawer (playlist or Effects) that `raiseDrawers()` keeps above the overlays | `OverlayWindow::uncovered()` cuts a shown drawer (shadow included) off the right of a rect; the toast takes its width and its centre from it, its height from the whole area (the picture is still under the drawer). `raiseDrawers()` shares the drawer lookup (`shownDrawers()`) | **fixed**: `round8/fix-R3-9/r3-9b.py` (no keys: long `--snapshot-prefix`, rc `snapshot`, playlist button clicked by posted mouse messages) at 816x600: before, toast (71,386,823,424) under the drawer (498,60,848,518) (`before-b.log`); after, toast (71,386,473,424) left of the drawer, same height, middle-elided (`after-drawer-toast.png`); without the drawer unchanged, full width (`after-no-drawer-toast.png`). The drag-and-drop `r3-9.py` could not run: the desktop was locked. A drawer opened or closed while a toast shows does not re-place it until the next message. Manual step: 816 px, Ctrl+L, drop a long-named .srt: the toast sits left of the drawer, elided |
| R3-10 Opening a recent file that fails to open wiped its saved length to 0 (Home showed "—") | `InputManager::delInput()` passes the input's `length` variable, 0 for an input that never opened, and `RecentsMRL::setTime()` wrote it into `lengths` unconditionally | `recents.cpp`: `setTime()` keeps the stored length when the closing input reports none (`length <= 0`), as `setLength()` already does; time and date still update as before (stock) | **fixed**: `round8/fix-R3-10/repro.py` (seeded deleted file 61000 ms and test-720p.mp4 55000 ms, rc `add` of the deleted one, Errors closed, then the good file played and stopped): before `lengths=60000, 0` (`before.log`), after `lengths=60000, 61000` (`after.log`); the good file still records its real length. Screenshot not taken: the desktop was locked. Manual step: Home card of a missing recent file, open it, close Errors: the card still shows its duration |
| R3-11 Preferences line edits and spin boxes 23 px tall beside 32 px selects (30 px visible) in the same column | The generated QSS sized only `PrefsPage QComboBox` (min-height plus its 1 px margin); a row's QLineEdit and QAbstractSpinBox kept Fusion's height | `theme.cpp`: a row's own line edits (`QFrame[role=prefsRow/prefsRowNext] > QLineEdit`, so not those inside spin boxes and editable combos) and its spin boxes get the select's box: the same margin, no vertical padding, `prefsSelectInner` min-height | **fixed**: `round8/fix-R3-11/r.py` (UIA rects, 1280x800): post-processing spin box, x264 level, record directory, preferred subtitle language, Force Aspect Ratio and both Audio spin boxes are 32 px with the selects' top and bottom (were 23); editable combos unchanged (28 px inner edit); captures `fix-R3-11/after-{light,dark}-*.png` |
| R3-12 Preferences > Hotkeys scrolled twice (page and action table) | The table's minimum (10 rows + header, 440 px) plus the rows around it exceeded the 608 px viewport at 1280x800; and the page is laid out height-for-width from preferred heights, where the table's Expanding policy kept QAbstractScrollArea's 192 px hint above any smaller minimum | `prefs_page.cpp`: the list's vertical policy is Ignored (it still takes all the free height, its explicit minimum counts); `theme_tokens.hpp`: `Prefs::HotkeysMinRows` 10 -> 3 | **fixed** at 1280x800 and taller: `round8/fix-R3-12/r.py` shows no page scroll bar on Hotkeys at 1280x800 (table 212 px) and 1280x1000 (table 412 px, fills); Audio still scrolls normally. Below about 760 px of window height (1024x700, 800x600) the page still scrolls too: the three rows under the table leave it under 3 rows, kept as the fallback |
| R3-13 Light playlist: row numbers 4.36:1 (3.91:1 hovered), selected current row's title 4.13:1 (duration 4.44:1, also 4.41:1 dark) | `RowDelegate::paint()` drew the numbers in Theme::Dim, under 4.5:1 on the light panel, and stacked the selection or hover ink on the current row's accent tint | `playlist_panel.cpp`: numbers in Theme::Mute in every state; one fill per row, the selection or hover ink, else the current tint | **fixed**: `round8/fix-R3-13/r.py` (rc + posted clicks, pixel sampling of the test window): light numbers 5.91:1 rest, 4.85:1 selected; current title 5.03:1, selected current title 4.51:1, duration 4.85:1; dark selected current 7.54:1 / 5.53:1. Hover not producible by posted messages; from tokens Mute 5.29:1 and the hovered current title 4.93:1 (light) |
| R3-14 Playlist row context menu: empty shortcut column; Sort by and Shuffle playlist without icons | `StandardPLPanel::addModelActions()` (shared by the playlist panel and the classic view) gave the Sort by submenu no icon, built Shuffle with `QIcon()`, and its entries carried no key text, although `IconSort`/`IconShuffle` exist and the menu style draws text after a tab in the shortcut column | `standardpanel.cpp`: Sort by gets `IconSort`, Shuffle `IconShuffle` (Text2, as the other entries); Save/Convert, Information and Remove selected show Ctrl+R, Ctrl+I and Del after a tab (display only, via `hotkeyText()`; the menu bar and the view's Delete handling keep acting on the keys). `menus.hpp`: `MENU_KEY_CONVERT` shared with the Media menu's Convert / Save entry | **fixed, build verified; live retest pending**: `qt-rebuild.sh` built and installed the DLL. `round8/fix-R3-14/repro.py` (right-click, screenshot, UIA dump) and `repro2.py` (posted messages) could not open the menu: the desktop was locked for the whole session and Qt ignores posted clicks and context-menu messages there. Manual step: play a file, Ctrl+L, right-click a row (both themes): Save/Convert Ctrl+R, Information Ctrl+I, Remove selected Del in the dim column; Sort by and Shuffle playlist have icons and align with the other rows; Convert / Save in the Media menu still shows Ctrl+R |
| R3-15 Continue watching card of an audio file with embedded cover showed the note placeholder | `ResumeCard` painted only a Thumbnailer frame of a local video; the recents keep an MRL, time, length and date but no art, so Home had nothing to show for audio (unlike `CardDelegate::artPath()`, which reads the item's art first) | `input_manager.cpp`: `delInput()` passes `decodeArtURL( p_item )` (the cached cover path) to `RecentsMRL::setTime()`; `recents.cpp/.hpp`: a parallel `arts` list saved as `RecentsMRL/arts` (read only with `listForExtras`, kept when a closing input has none, cleared with the list) and `art( mrl )`; `home_page.cpp`: the card paints its art, else the video frame, as the library's cards | **fixed**: `round8/fix-R3-15/repro.py` (cover-art mp3 played 7 s, then alpha.wav, Home; then a restart on the same profile): before the note placeholder (`played-before.png`, `restart-before.png`), after the cover on the card in both (`played-after.png`, `restart-after.png`); alpha.wav keeps the placeholder. `neighbour.py`: a video card from an ini without `arts` still shows its frame (`video-after-late.png`). Captured with PrintWindow: the desktop was locked |
