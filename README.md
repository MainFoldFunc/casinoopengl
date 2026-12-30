# HOUSE EDGE

HOUSE EDGE is a C++17, top-down casino simulation rendered with OpenGL 3.3
and GLFW. The game, assets, and tests are all contained in this repository.

## Build and run

The build uses `g++`, GLFW, OpenGL, ALSA, zlib, and pthread support. On Debian
or Ubuntu, install the native build dependencies with:

```sh
sudo apt-get update
sudo apt-get install build-essential libglfw3-dev libgl1-mesa-dev \
  libasound2-dev zlib1g-dev
```

Build and start the game:

```sh
make
make run
```

You can also run the built executable directly:

```sh
./build/app
```

The executable requires OpenGL 3.3 Core support and a working GLFW display.
It falls back to a silent audio backend if ALSA cannot be opened.

## Controls

| Key | Action |
| --- | --- |
| Enter / Space / left click | Start from the title screen |
| WASD / arrow keys | Move |
| E | Open contact with a nearby guest |
| 1 / 2 / 3 | Choose menu options, career path, or upgrade |
| C | Collect an open payment offer |
| X | Start the evacuation |
| K | Quick-buy the next affordable upgrade |
| M | Toggle music |
| F1 | Toggle help |
| F11 | Toggle fullscreen |
| F12 | Save a screenshot |
| Escape | Close a help/menu overlay or quit from the title |

F12 screenshots are written to `screenshots/` by default. Override the
directory with `./build/app --shotdir DIR`.

## Developer targets

```sh
make selftest  # run the headless 89-check gameplay test
make shots     # render nine deterministic screenshots into screenshots/
make live      # run the X11/XWayland live playthrough
make assets    # regenerate PNG atlases and src/gen/*.h
make clean     # remove build/ and build/obj/
```

`build/` is currently tracked in git, so `make clean` will remove tracked
artifacts and appear as deletions until they are rebuilt. `make` restores
the executable and object files.

`make live` uses Python 3 only (it has no third-party Python dependencies),
but it additionally requires `libX11.so.6`, `libXtst.so.6`, and a reachable
X11 or XWayland display through `$DISPLAY`:

```sh
DISPLAY=:0 make live
```

The live test writes screenshots and logs under `build/live/`. `make shots`
accepts no extra arguments, but it is equivalent to:

```sh
./build/app --shots screenshots --seed 1
```

## CLI options

```text
--nosave    Do not read or write the save file
--fresh     Ignore existing save data for this session
--mute      Start with sound muted
--seed N    Fixed RNG seed
--selftest  Run the headless input / gameplay self-test
--shots DIR Render title/night/day-after screenshots and exit
--shotdir D Directory for F12 screenshots (default: screenshots)
--seconds N Quit automatically after N seconds
--help      Show CLI help
```
