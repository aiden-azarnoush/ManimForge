# ManimForge

A visual editor for [Manim](https://www.manim.community) animations. Place objects on a stage, arrange their animations and your music on a timeline, press play to preview, and render the final video with Manim. No Python code required.

![ManimForge editor](docs/screenshot.png)

> [!NOTE]
> ManimForge does not replace Manim. It writes a normal Manim Community Edition script for you and runs Manim to render it, so the video looks exactly like hand-written Manim. You can also export the script and keep editing it by hand.

## Download and run

1. **Install Manim.** Follow the official guide for your system: [docs.manim.community/en/stable/installation.html](https://docs.manim.community/en/stable/installation.html). The short version is `pip install manim`, plus FFmpeg, and a LaTeX distribution if you want equations.
2. **Download ManimForge** from the [Releases page](https://github.com/aiden-azarnoush/ManimForge/releases) for your system (macOS `.dmg`, Windows `.zip`, or Linux `.tar.gz`), then open it.
3. **Try the example.** Choose **File → Open Example**, press **Space** to play, then click **Render**.

> [!CAUTION]
> The app is not code-signed yet. On macOS, the first time you open it, right-click **ManimForge** and choose **Open**. On Windows, click **More info → Run anyway** if SmartScreen appears. The Linux build expects Qt 6 to be installed (`sudo apt install qt6-base-dev qt6-multimedia-dev`).

> [!TIP]
> If Render says it cannot start Manim, open **Edit → Settings**, type how you start Manim (for example `manim`, `python3 -m manim`, or the full path to `manim` inside your virtual environment), and click **Test**.

## Making your first animation

1. Click an object in the toolbar (**Text**, **LaTeX**, **Circle**, **Square**, and so on). It appears on the stage with an entrance animation already on its timeline track.
2. Drag the object on the stage to place it. Hold **Shift** to snap to quarter units.
3. Add more animations: double-click an empty spot on the object's track, or right-click it, and pick **Move To**, **Rotate**, **Change Color**, **Fade Out**, and more.
4. Drag clips to move them in time, and drag their edges to make them longer or shorter.
   Drag a clip up or down onto another row to give that animation to a different object, and drag a name on the left up or down to change which object sits in front (the top row is drawn in front).
5. For a **Move To** clip, select it and drag the object on the stage to set where it goes.
6. Drop an audio file (MP3, WAV, M4A, ...) onto the timeline, or click **+ Audio…**, and drag it to where it should start.
7. Press **Space** to preview, then click **Render**. When Manim finishes, ManimForge offers to play the video or show its folder.

> [!IMPORTANT]
> The stage is a quick preview drawn by ManimForge so you can scrub instantly. Shapes, positions, timing and colours match Manim closely; text and LaTeX are approximated. The rendered video is always the real Manim output.

## Features

| Area | What you can do |
|---|---|
| Objects | Text, LaTeX (MathTex), Circle, Square, Rectangle, Triangle, Dot, Line, Arrow, Axes |
| Animations | Create, Write, Fade In, Grow From Center, Fade Out, Uncreate, Move To, Scale, Rotate, Change Color, Indicate |
| Easing | Manim's own rate functions: smooth, linear, rush_into, rush_from, ease_in_out_sine, ease_out_back, there_and_back, double_smooth |
| Timeline | One track per object, drag and resize clips, drag clips between rows, reorder rows to change layering, snapping to other clips and the playhead, zoom with Ctrl + scroll |
| Audio | Any number of audio tracks with waveforms, start time and gain; mixed into the video by Manim |
| Preview | Instant playback and scrubbing with audio, no rendering needed; play, frame-step, loop and zoom controls sit right above the timeline |
| Render | Low (480p), Medium (720p), High (1080p) or 4K, with a live log and progress bar |
| Projects | Saved as readable JSON (`.mforge`), full undo and redo |
| Export | **File → Export Manim Script** writes a standalone `.py` you can render with `manim -pqm file.py ForgeScene` |

## Keyboard shortcuts

| Key | Action |
|---|---|
| Space | Play or pause |
| Home, End | Go to start, go to end |
| , and . | Previous or next frame |
| Arrow keys | Nudge the selected object (Shift for bigger steps) |
| Delete or Backspace | Delete the selection |
| Ctrl/Cmd + D | Duplicate |
| Ctrl/Cmd + Z, Ctrl/Cmd + Shift + Z | Undo, redo |
| Ctrl/Cmd + R | Render |
| Ctrl/Cmd + E | Export Manim script |
| Ctrl/Cmd + scroll on the timeline | Zoom the timeline |

## Building from source

ManimForge is written in C++17 with Qt 6 (Widgets and Multimedia) and builds with CMake.

> [!WARNING]
> You need Qt **6.4 or newer** with the **Qt Multimedia** module. On macOS and Windows the easiest way is the [Qt online installer](https://www.qt.io/download-qt-installer-oss); tick "Qt Multimedia" under your Qt version.

**macOS** (with [Homebrew](https://brew.sh)):

```bash
brew install qt cmake
git clone https://github.com/aiden-azarnoush/ManimForge.git
cd ManimForge
cmake -B build -DCMAKE_BUILD_TYPE=Release -DCMAKE_PREFIX_PATH="$(brew --prefix qt)"
cmake --build build -j
open build/ManimForge.app
```

**Ubuntu / Debian:**

```bash
sudo apt install build-essential cmake qt6-base-dev qt6-multimedia-dev libgl1-mesa-dev
git clone https://github.com/aiden-azarnoush/ManimForge.git
cd ManimForge
cmake -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build -j
./build/ManimForge
```

**Windows** (Visual Studio 2022 and Qt from the online installer):

```bat
git clone https://github.com/aiden-azarnoush/ManimForge.git
cd ManimForge
cmake -B build -DCMAKE_PREFIX_PATH=C:\Qt\6.7.3\msvc2019_64
cmake --build build --config Release
C:\Qt\6.7.3\msvc2019_64\bin\windeployqt.exe build\Release\ManimForge.exe
build\Release\ManimForge.exe
```

The build also produces `mforge-export`, a small command-line tool that turns a project into a Manim script:

```bash
./build/mforge-export examples/demo.mforge demo.py
manim -pqm demo.py ForgeScene
```

### Publishing a release

The included GitHub Actions workflow builds macOS, Windows and Linux packages on every push. To publish downloads on the Releases page, push a version tag:

```bash
git tag v0.1.0
git push origin v0.1.0
```

## How it works

```
 Stage + Timeline + Inspector  ──edit──▶  Project (.mforge JSON)
                                               │
                         ┌─────────────────────┴─────────────────────┐
                         ▼                                           ▼
              Evaluator (C++ preview)                  ManimGenerator (Python script)
              draws any moment instantly                         │
                                                                 ▼
                                                     manim render  ──▶  video.mp4
```

Manim normally plays animations one `self.play(...)` call after another, while an editor thinks in tracks that overlap freely. The generated script includes a small helper, `ForgeTimeline`, that runs the whole timeline inside one `play()` call and starts every clip at its exact time. Each Manim animation is built at the moment its clip starts, so it picks up the object's current position and colour, just like the preview.

Project layout:

```
src/
  model/      Project data, JSON save/load, preview evaluator
  codegen/    Project → Manim Python script
  ui/         Main window, stage, timeline, inspector, settings
  audio/      Audio playback and waveform decoding
  render/     Runs Manim and reports progress
  tools/      mforge-export command-line tool
examples/     demo.mforge (also under File → Open Example)
```

## Ideas for later

- Transform one object into another (Manim's `Transform` and `ReplacementTransform`)
- Graphs of functions on Axes
- Grouping objects and animating the group
- Camera moves (`MovingCameraScene`)
- A quick low-quality Manim preview of a single clip from inside the editor

Contributions and suggestions are welcome through issues and pull requests.

## Credits and license

Manim is developed by the [Manim Community](https://www.manim.community) and was originally created by Grant Sanderson ([3Blue1Brown](https://www.3blue1brown.com)). ManimForge is an independent project and is not affiliated with either.

ManimForge is released under the MIT License. See [LICENSE](LICENSE).

Written by Aiden Azarnoush · [aiden-azarnoush.github.io](https://aiden-azarnoush.github.io) · [LinkedIn](https://www.linkedin.com/in/aidenazar/)

*Dedicated to my mother, Simin Nematpour, my true love.*
