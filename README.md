# Port Calder

An original open-world driving game written in C++ with GLUT and OpenGL. You are Juno Vale, a courier in a small harbor city. There are no asset files: every model and texture is made by the code.

## Play it on Windows

Open `bin/Win64` and run `PortCalder.exe`. Keep `libfreeglut.dll` in the same folder.

## Build it in Code::Blocks

1. Open `PortCalder.cbp`.
2. Pick the `Win64` build target. Use `Win32` if your compiler is an older 32-bit MinGW.
3. Press F9 to build and run.

freeglut is already in the project, so there is nothing else to install. If you see "cannot find" or "incompatible" errors about freeglut, switch to the other target. If Windows can't run the build because `g++` is missing, install the Code::Blocks package whose name includes `mingw`.

## Build it elsewhere

- Linux: `sudo apt install g++ cmake freeglut3-dev`, then `cmake -S . -B build && cmake --build build && ./build/portcalder`
- Mac: install CMake and run the same `cmake` commands. GLUT comes with macOS. This has not been tested on a Mac.

## Controls

| Key | Action |
| --- | --- |
| W A S D | Walk or drive |
| Mouse or arrow keys | Look around |
| Shift | Sprint |
| Space | Jump, or handbrake in a car |
| E | Enter or leave a car |
| Left click or F | Fire the stunner |
| H | Horn |
| M | City map |
| T | Skip ahead two hours |
| P or Esc | Pause |
| F11 | Full screen |

## How it plays

- Walk into the amber beacon outside Lantern Couriers to start a job. There are five story jobs, then endless timed deliveries.
- Taking occupied cars, hitting people and using the stunner in public raise your heat. The Harbor Patrol then chases you.
- To lose the patrol, stay out of sight for a while, or stop under the respray garage canopy ($100, which also repairs the car).
- Progress and cash are saved in `portcalder.sav` after each job.

## Where things are

| File | What it holds |
| --- | --- |
| `src/main.cpp` | Window, input, camera, sky, lighting and drawing order |
| `src/world.cpp` | City layout, buildings, roads, props and collision |
| `src/gfx.cpp` | Textures, cars, people and trees |
| `src/game.cpp` | Driving physics, traffic, pedestrians, patrol and jobs |
| `src/hud.cpp` | Map, meters, text and menus |

Good first changes: car speed and grip in the `SPEC` table (`gfx.cpp`), jobs in `writeMissions()` (`game.cpp`), and which district goes where in `zoneOf()` (`world.cpp`).

`portcalder --bot` plays the story jobs by itself without drawing and prints the result. It resets the save file.

freeglut is included under its own license, in `freeglut/COPYING.txt`.
