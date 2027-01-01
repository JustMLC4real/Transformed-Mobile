# The guest: the game's own code, for ARM64

Transformed Mobile runs the PC version of Sonic & All-Stars Racing Transformed on Android. The game's source is not in
this folder: it is [Re-Transformed](https://github.com/Tyaap/Re-Transformed) by Tyaap, which this builds on. It was
written for Windows, and it is compiled here nearly as it is, with 64 bits as in Tyaap's own 64-bit version. That
compiled game is called the *guest*. The Android program that loads it and stands in for Windows is the *host*
(`host/README.md`).

This folder has what the compiler needs for that and a phone doesn't have: headers with the names of Windows, Wwise,
Steam and x86, and a handful of source files.

## From a source file to code on the phone

1. `scripts/build_guest.py` takes the list of files from Re-Transformed's Visual Studio projects and adds those in `src/`.
   The larger tables of the original aren't in the source: `scripts/program_tables.py` makes them out of the builder's own PC
   program first.
   A few files are left out (`LEFT_OUT` in the script, and the table below).
2. Clang compiles each for 64-bit Android, with a few habits of Microsoft's compiler (`FLAGS` in the script). The game's data
   files are those of a 32-bit program: their classes have pointers of 4 bytes. Re-Transformed's own `DataConvert` turns
   each file into this build's layouts as it is loaded. Saved games are the same in both.
3. Before every file comes `include/guest_prefix.h`, with what Microsoft's compiler knows by itself. The folder
   `include` is searched before all others, so `#include <windows.h>` in the game finds the one here.
4. `scripts/android/link_guest.py` links all objects to one library, `build/game.so`, with a list in it of what the host has to
   give, such as `CreateFileA` or `h_SndPost` (`include/GameImage.h`); `build/undefined.txt` has those names too. The C
   library's functions, such as `malloc`, come from Android itself.
5. On the phone the host loads the library as any other, fills in that list, and calls the game's `WinMain`.

**A long has 64 bits on Android and 32 on Windows.** So the game's source has none left: they are `int` there. After an update
of Re-Transformed the new ones have to be changed too; `build_guest.py` stops at a `long` that it finds.

After a change to a file here or in the game:

    python scripts/build_guest.py "<part of the path>" -v     (must end with "0 failed")
    python scripts/android/link_guest.py                              (must end with "0 errors")

Only what changed is compiled again, with every file that includes a changed header. All of it takes minutes: that happens
the first time, with `-a`, and after a change of the compiler's options.

## include/

Stand-ins, written from what the game uses. **Names, values, sizes and layouts are those of the real interface**, as the
game's code and data depend on them. Many headers are only there because the game includes them, and say so in one line.

| Files | Stand in for |
|---|---|
| `GameImage.h` | nothing: what the game's library and the host give each other |
| `guest_prefix.h` | what Microsoft's compiler and C library have and clang with Android's headers has not |
| `windows.h` | Windows, by subject in `win_types.h`, `win_kernel.h`, `win_user.h`, `win_shell.h`, `unknwn.h` (COM), `guiddef.h` |
| `dinput.h`, `xinput.h`, `sensorsapi.h` | keyboard and game pads, and the tilt sensor |
| `xmmintrin.h`, `emmintrin.h`, `intrin.h` | the vector instructions of x86, written with those of ARM |
| `AK/` | Wwise, the sound engine: `ak_min.h` and the files it takes in. The sound itself is made in the host |
| `steam_api.h` | Steam, which isn't there: no friends, no online play. Only the saved files do something |
| `SlSceneOnePass.h`, `SlSceneShortcuts.h` | nothing: what `src/` adds to the game's drawing |
| `ParityTest.h` | nothing: the picture test in `src/test/` |
| `HeldWorld.h` | nothing: how the tests in `src/test/` hold the world still |
| `Mods.h` | nothing: the player's mods (`src/Mods.cpp`) |
| `HornetShake.h` | nothing: the start screen's setting that has AGES's car rock as in Daytona USA (`src/HornetShake.cpp`) |
| `UnlockEverything.h` | nothing: the start screen's setting that opens everything (`src/UnlockEverything.cpp`) |

Direct3D 9's headers come from DXVK (`third_party/dxvk`).

## src/

| File | What it is |
|---|---|
| **`runtime/`** | **what the game expects of Visual C++, Windows and other libraries** |
| `text_functions.cpp`, `text_format.cpp`, `text_scan.cpp`, `sort.h` | the C library's `printf`, `scanf`, `strtok`, `rand` and `qsort`, as Visual C++ has them (`qsort` step for step: equal racers keep the PC's order) |
| `windows.cpp` | locks, and counting between threads |
| `game_image.cpp` | what the host gets to see of the game's library |
| `host_layouts.cpp` | checks that the structures the host shares with the game have the same layout in both |
| `direct_input.cpp` | DirectInput: a keyboard and the game pads |
| `sound.cpp` | the part of the Wwise stand-in that calls back into the game |
| `steam_storage.cpp` | the save game, as a file on the device |
| `inline_bodies.cpp` | functions that Visual C++ makes in some other file than where clang wants them |
| **`scene/`** | **added to the game's drawing, and called from there** |
| `SlSceneOnePass.cpp` | the light of the scene drawn in one pass instead of four, which a phone's graphics chip needs. The work is in `SlSceneLightPass.cpp`, with the programs of `SlSceneLightPrograms.cpp` and `SlSceneLightShaders.h` |
| `SlSceneLazyCopy.cpp` | the copy of the scene for the water, made only in frames that need it |
| `SlSceneShortcuts.cpp` | a switch for each of these shortcuts, here and in the game's own files, that leaves it out: a frame is then drawn as the original draws it |
| **`test/`** | **tests that run inside the game** |
| `DeviceTest.cpp` | the app's device test: holds the world still while the picture levels take turns; `host/app/device_test.cpp` measures them |
| `ParityTest.cpp` | holds the world still at chosen moments of a race and saves the same frame drawn in several ways; `dev/android/parity.py` compares them |
| **`replaced/`** | **what stands in for files of the game that cannot work here; see the table below** |

The texts of the programs in `scene/` may not change by a byte without `scripts/shader_variants.py` and
`scripts/make_shaders.py` after it, as they are compiled beforehand and found by a sum of the text.

These files of the game are left out, and those in `replaced/` stand in for them:

| Left out | Why | Instead |
|---|---|---|
| `SlRenderProbe.cpp` | measures Direct3D by changing x86 code | the same name |
| `SlCallStack.cpp` | walks an x86 stack | the same name |
| `SlDisplayVrr.cpp`, `SlFrameLatency.cpp` | pace frames for PC screens and drivers | the same names |
| `SlDxvk.cpp` | starts the DXVK that is linked into the PC version | the same name: the host's Direct3D 9 is DXVK already |
| `CriSmpMvSoundPc.cpp`, `m2vamc`, `m2vaprd`, `dct/` | the movies' sound and x86 picture decoder | `CriMovie.cpp`: the host plays the movies |
