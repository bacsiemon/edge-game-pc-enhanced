# EDGE PC Enhanced

A drop-in enhancement mod (`XINPUT1_3.dll`) for the Steam PC version of **EDGE**. All fixes and features run at load time without modifying `edge.exe`.

## Features

### Graphics & Visuals
- **Rainbow & Prism Color Fix**: Restores animated rainbow colors on prisms, platforms, and goal tiles, even with overlays like RTSS.
- **Platform Themes (`pc`, `mobile`, `java`, `custom`)**: Switch live between PC, Android, and Java visual presets under **Options → Graphics → `theme`**, or pick **`custom`** to mix and match 20 individual elements (including Dark Cube / solid ghost **`overlap effect`**).
- **Winter Theme (`winter theme`)**: Toggle EDGE's seasonal winter level variants (`1st contact`, `darkcube`, `hangout`, plus custom `_winter` levels) between **`auto`** (December 1 – January 2), **`off`**, and **`on`** year-round under **Options → Graphics**.
- **Live Graphics Preview**: Opening **Options → Graphics** from the Main Menu shows an interactive 3D showcase level with live hover previews.
- **Post-Processing & AA**: Configurable **`prism vfx`**, **`chromatic aberration`**, **`motion blur`** (camera, per-object, or both), **`anti-aliasing`** (`2x`–`16x` MSAA), and crisp pause/debrief backgrounds.
- **Edge Timer Styles**: Choose **`2D`**, **`2D scaled`**, or Android-style **`3D`** floating edge timers.
- **Live Pause Visuals & Crisp Fonts**: Keeps decorative colors/animations alive while paused, and keeps 2D text sharp at fractional UI scales.

### Display, Menus & HUD
- **Display Modes & Free Resize**: Switch between **`fullscreen`**, **`windowed`** (freely resizable), and **`borderless`** (`Alt+Enter` supported), plus **`ui scale`** and **`auto scale`**.
- **60 FPS+ Smooth UI**: High-refresh-rate animations across menus, fades, borders, minimap, pause slide-in, HUD toasts, and credits.
- **Redesigned Menus & Mouse Support**: Categorized **Options** with row-anchored setting tooltips, Android-style category cards with progress bars, rank-time panels in Level Select, prism/score card flip, and full mouse hover highlights.
- **Customizable HUD**: Independent **Timer** (with gold **`PB`** target), **Prism Counter**, **Speedometer** (with prism-boost meter), and **Minimap** — each with size, opacity, 3×3 anchor positioning, offsets, automatic overlap avoidance, and selectable time format (`0'00"00` / `0:00.00`).

### Gameplay & Camera
- **Turbo Mode**: Android's high-speed Turbo physics with its own separate scores, ranks, and PB ghosts (toggleable from **Edge Challenge** or **Scores**).
- **Ghosts (`ghost >`)**: Independently configure **`personal best`** (gold), **`any% speedrun`** (cyan, fastest level time), and **`100% speedrun`** (magenta, fastest all-prisms time) ghosts—each selectable as **`off`**, **`default`** (translucent glow), **`solid`** (opaque cube with player-style shadow and overlap effects), **`mobile hint`** (20-slice hologram), or **`java hint`** (interlaced scanline wave), plus optional floating **`edge timer`** and **`off-view arrows`** toggles. All three tracks record automatically, stay separated by Normal/Turbo mode, and switch live in Pause Options.
- **Camera Controls**: Adjustable **`cam distance`**, **`dolly zoom`** (including true orthographic `mobile`/`0` framing), and **`cam follow`** presets (`default`, `clamped`, `tight`).
- **Roll Cancel (`roll cancel`)**: Eliminates 90° turn lockouts on early rolls and floor-level wall grabs while preserving vanilla feel.
- **Checkpoint Notification (`checkpoint`)**: Choose **`off`**, **`flash`** (vanilla white cube flash), **`arrow`** (spinning 3D rainbow arrow above the cube), or **`both`** whenever you reach a new checkpoint.
- **Quality of Life**: All official levels & bonus modes unlocked without the broken Steam group check, **`skip intro`**, instant restart from Debrief, and fixed Steam leaderboards for modded level lists.
- **Custom Level Categories**: Drop-in XML level packs in `levels/` with scrollable category cards, custom endings/credits, and loose `sfx/` level-name voice support.

### Audio
- **0–100 Volume Sliders**: Smooth **`sounds`** and **`music`** sliders instead of on/off toggles.
- **PC / Java Soundtrack & Multi-Format Music**: Switch live between **`pc`** and **`java`** playlists via `music/playlist.xml`, with support for `.ogg`, `.mp3`, `.wav`, `.flac`, `.mid`/`.midi` (SF2 SoundFonts), `.m4a`, `.aac`, `.opus`, and more.
- **Audio QoL**: Selectable **`music start`** (`land` / `fall`), **`mute when unfocused`**, instant debrief music, and refined hint ghost SFX.

---

## Installation

1. Ensure your Steam PC `edge.exe` is unmodified.
2. Download the latest release `.zip` from [Releases](https://github.com/bacsiemon/edge-game-pc-enhanced/releases) and extract its contents into your EDGE folder (e.g. `C:\Program Files (x86)\Steam\steamapps\common\EDGE`), merging folders when prompted.
3. Launch EDGE normally through Steam.

To uninstall, delete `XINPUT1_3.dll` (and any optional added `music/` or custom level files) from your EDGE folder.

## Settings & Portable Folder

- Mod settings (`edgemod_settings.ini`), Turbo scores (`edgemod_turbo_scores.ini`), and PB ghosts (`ghosts/`) are stored in `%LocalAppData%\Two Tribes\EDGE\`, leaving vanilla saves untouched.
- **Move settings into the game folder**: Run `link_settings_to_game_folder.bat` (included in releases) while EDGE is closed to safely move `%LocalAppData%\Two Tribes\EDGE\` into `<EDGE>\settings\` and link it via a symbolic link / NTFS junction. Re-run the script anytime to restore files back to `%LocalAppData%`.

## Adding Custom Levels

1. Copy your `.bin` level file into `levels/` (and matching `.eso` terrain model into `models/`, if any).
2. Create a new `.xml` file in `levels/` or `levels/custom/` (for example `levels/my_pack.xml`)—no need to edit `levels/mapping.xml`:

```xml
<?xml version="1.0" encoding="utf-8"?>
<levels>
  <custom name="my pack" shortname="my pack">
    <level filename="my_level_1" />
    <level filename="my_level_2" name_sfx="my_voice" />
  </custom>
</levels>
```

- **Insert into existing categories**: Use `<standard>`, `<extended>`, or `<bonus>` instead of `<custom>`, with optional `pos="1"` / `pos="-1"` or `before="..."` / `after="..."` on `<level>`.
- **Optional extras**: `id="..."` (custom save ID), `levelno="..."` (custom displayed number), `levelcomplete="category|standard|extended|bonus|none|<bin>"` (ending/credits), loose voice clips at `sfx/levelsfx_<name_sfx>.wav|.mp3|.flac`, and music assignments in `music/playlist.xml`.

---

## Building from Source

**Requirements:** Windows, Python 3, Visual Studio 2022 (C++ Desktop / x86 build tools), and an unmodified `edge.exe`. Set `EDGE_GAME_DIR` or pass `--game-dir <path>` if EDGE is outside standard Steam libraries.

```powershell
py build_dll.py --stage    # Build XINPUT1_3.dll and verify patches offline
py build_dll.py --verify   # Verify hashes of edge.exe and XINPUT1_3.dll
py build_dll.py --apply    # Verify edge.exe and install XINPUT1_3.dll
py build_dll.py --restore  # Remove XINPUT1_3.dll
```
