# The host: what takes the place of Windows

Transformed Mobile runs the PC version of Sonic & All-Stars Racing Transformed on Android and iOS. It builds on the game source
of [Re-Transformed](https://github.com/Tyaap/Re-Transformed) by Tyaap.

That source is written for Windows and builds for 64 bits as well as for 32. Here it is compiled for a 64-bit phone, into one
library, `build/game.so` (`scripts/build_guest.py`, `scripts/android/link_guest.py`; on iOS `game.dylib`). It is called the
*guest*. Everything in this folder is the *host*: the code that loads that library, gives it what it expects of Windows, and
shows and plays what it makes. Both systems have it. What only one of them has is in `../android` and `../ios`, or, beside
what the other has for the same, in a file whose name ends in `_android` or `_ios`. What follows tells how it goes on Android.

Both live in one process and call each other directly. How such a call goes, and what to mind when you write a function
for the game, is told at the top of `guest.h`. **Read that first.** In short: the game calls host functions by name through
a list, and a DWORD, a LONG and a wchar_t are smaller there than Android's own long and wchar_t.

## From start to picture

1. The app starts `GameActivity`, which calls `start` in `../android/native/game_screen.cpp`: the log goes to a file, the options
   become arguments and environment variables. (`shell/main.cpp` does the same for a run from a shell, without the app.)
2. `run.cpp` sets up the folders and the crash report, and lets `image/loader.cpp` load the game's library, and give it a
   function of the host for each that it wants (`imports.cpp`). What the host doesn't have is listed in the log as
   "missing".
3. A thread of its own runs the game's constructors and then its `WinMain`.
4. The game opens its window (`windows/user.cpp`), reads its files (`kernel_files.cpp`, with the paths from `host_path.cpp`),
   starts its threads (`kernel_threads.cpp`), and asks for Direct3D 9.
5. The graphics part gives it objects that look like Direct3D's, and passes every call on to the renderer, which draws with
   Vulkan on the app's window.
6. Each frame ends in `Present`. Before it, `HostFrameWait` holds the game while the app is away; after it,
   `HostFrameShown` counts the frame and tells Android what it cost.

Meanwhile the app passes on fingers, keys and pads (`../android/native/game_screen.cpp` to `windows/input.cpp`); the game
finds them as Windows would have given them.

## Which folder does what

| Folder | Subject |
|---|---|
| `guest.h` | what every file builds on: types, the rules for calls, `Log`, the tables of functions (`EXPORTS`) |
| `run`, `crash_report` | starting the game, the log, and what is told when it crashes |
| `image/` | the game's library: loading it (`loader`), the functions that it can call (`imports`), the keys of the game's files, out of the player's own PC program (`program_keys`), names for the log (`function_names`) |
| `windows/` | what the game asks of Windows. `kernel_*` is kernel32: handles and waiting (`objects`), `threads`, `files` with `host_path`, `time`, and the rest (`system`). `user` is the window and its messages, `input` what is pressed in it: fingers, keys and pads |
| `online/` | racing together, where the game thinks that it does so by Steam: `service` keeps the lobbies and passes packets on, `client` is the phone's side of it, `mail` makes sure that what has to arrive does, and `packet` tells what they send each other. `calls` has the functions for the game, whose stand-in for Steam is made of them (`../guest/src/runtime/steam_online.cpp`). `../server` makes a program for a server of the same service |
| `crt/` | the few functions of the C library that the game does not take from Android itself: files by their Windows names, the clock, numbers with a fraction in text |
| `d3d9/` | Direct3D 9, passed on to the renderer. `d3d9.cpp` tells how |
| `justvk/` | JustVK, the renderer: Direct3D 9 as the game sees it, and in its folder `vulkan/` what makes Vulkan of it. See below |
| `sound/` | plays the game's own sound banks and mixes them for Android's audio output. The start screen uses it too. `sound.h` explains the words and the files |
| `movie/` | plays the game's movie files (.usm): the picture (MPEG-1, `video`) and the sound (`adx`), decoded a few pictures ahead on a thread of their own |
| `art/` | makes the app's look, from pictures and letters to touch buttons, out of the player's own copies of the game. `art.h` explains it |
| `app/` | only in the app: its test of the device (`device_test`), which looks at the pictures too (`picture_check`), what a frame costs (`frame_cost`), and what is noticed while playing (`play_watch`) |
| `driver/` | in each renderer that uses Vulkan: a window of the port's own for a driver that has none, and faults of drivers, to try things out |
| `shell/` | only in the program for test runs without the app: pictures to files, pretended fingers |
| `libraries/` | code of others, left as it is: `libarchive` and `liblzma` (packed files), `jxr` (JPEG XR pictures) |

More about `d3d9/`: most functions are generated (`scripts/gen_d3d9.py`); those that lock memory, make devices or
present are written by hand. `dxt` and `astc` make the PC's packed pictures into the kind that phone video chips know,
and `scene_scale` says how large the 3D scene is drawn. Each renderer is a library of its own with the same way in: JustVK,
DXVK (Android, `../android/dxvk`) and JustMTL (iOS, `../ios/justmtl`).

### JustVK, the renderer, `justvk/`

| File | Subject |
|---|---|
| `interface9` | the way in, and what the game is told that the graphics chip can do |
| `device9`, `state9`, `resources9` | Direct3D's device: what the game has set, and its buffers, textures and surfaces |
| `painter` | from that state to Vulkan's commands. **Read its head first**: it tells how a phone's chip wants to be drawn on |
| `programs`, `passes` | what Vulkan wants to have beforehand: shaders with all their states, and into what is drawn. Both are kept, the first also on the device |
| `shader/` | the game's shaders, from Direct3D's shader model 3 to SPIR-V. `translate.h` tells what comes out |
| `picture`, `memory`, `work` | pictures and what they are used for, memory, and the batches of work that are sent to the chip |
| `screen` | the app's window |
| `driver`, `ways` | the phone's Vulkan driver, and what some of those do wrong |
| `phone` | for testing: passes for another phone (`dev/android/phones.py`) |
| `measure`, `pass_times` | for looking: `SASRT_VKLOG=1` and `SASRT_PASSTIMES=1` put in the log what is done and how long it takes |

## Building and testing

`python scripts/android/build_host.py` compiles every `.cpp` here and in `../android/native`, and links two things:
`libsasrt.so` for the app, and `sasrt`, the program for a shell. `scripts/ios/build_host_ios.py` does so for iOS. Which folders go in which is at the top of that script. A new `.cpp` is found by itself.
`#include` names a file from this folder (`"image/loader.h"`), or one beside it by its name alone.

To give the game another function: write it in the file of its subject, with a prefix for where it comes from (`K_`,
`U_`, `C_`, or `h_` for the port's own), and add it to the table at the end of that file, by the name that the game calls it
by. A structure that both sides use gets a line in `guest/src/runtime/host_layouts.cpp`, which checks that they agree on it.
