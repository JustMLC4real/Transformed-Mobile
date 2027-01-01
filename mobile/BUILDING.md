# Building Transformed Mobile

The result is `build\apk\sasrt.apk`: one app that may be shared, as nothing of the game is in it.

## What you need

- Windows, Python 3.12 or newer with `numpy`, git, and a Java JDK (17 or newer).
- In Android Studio's SDK folder (`%LOCALAPPDATA%\Android\Sdk`): the NDK `29.0.14206865`, the build-tools and a platform.
- Your own `.ipa` of the iOS version and your own installed PC version. They are read, never changed: the build leaves out of the app what is literally in the PC version's program, and checks that nothing of either is in it.

## Building

In `mobile`, the first time:

```
python build.py --ipa "C:\path\to\game.ipa" --pc "C:\Program Files (x86)\Steam\steamapps\common\Sonic & All-Stars Racing Transformed"
```

The two places are remembered in `paths.json`; after that `python build.py` is enough. It takes about eight minutes.
`python build.py check` only looks whether everything is there, and `python build.py install` also puts the app on the connected device.
DXVK's source is downloaded the first time, and gets the changes in `patches\dxvk.patch`. After changing it yourself, `python scripts\dxvk_patch.py` writes them there.

To build only what you changed, in this order:

| Changed | Command |
|---|---|
| The game's source or `guest\` | `python scripts\build_guest.py "<part of the path>" -v` (must end with `0 failed`), then `python scripts\android\link_guest.py` (`0 errors`) |
| The text of a shader | `python scripts\shader_variants.py`, then `python scripts\make_shaders.py local`: Android has no Direct3D compiler, so every variant is made beforehand |
| `android\native\`, or the rest of `host\` (not `justvk\` or `driver\`) | `python scripts\android\build_host.py` |
| `host\justvk\` | `python scripts\android\build_justvk.py` |
| `host\driver\` | both of the next two: it goes in each renderer |
| DXVK or `android\dxvk\` | `python scripts\android\build_dxvk.py -i` |
| The rest of `android\`, and after any of the above | `python scripts\android\build_apk.py`, or with `install` |
| Before sharing | `python scripts\android\check_apk.py` |

Without a part of the path everything that changed is compiled, also what uses a changed header.

## For iPhone and iPad

The result is `build_ios/TransformedMobile.ipa`, not signed: SideStore, AltStore and the like do that with the player's own Apple account. It needs a Mac with Xcode, `paths.json` as above, `build/shaders` and `build/gen/chip_programs.inl` (both made on Windows, with Microsoft's compiler for shaders: `make_shaders.py` and `chip_programs.py`), and MoltenVK in `third_party/moltenvk` (`MoltenVK-ios.tar` of its releases, unpacked). In `mobile`, with `SASRT_PLATFORM=ios` in the environment, in this order:

| Changed | Command |
|---|---|
| The game's source or `guest/` | `python3 scripts/build_guest.py`, then `python3 scripts/ios/link_guest_ios.py` |
| `ios/justmtl/`, `host/justvk/` | `python3 scripts/ios/build_justmtl.py`, `python3 scripts/ios/build_justvk_ios.py` |
| `ios/native/`, or the rest of `host/` | `python3 scripts/ios/build_host_ios.py` |
| Any of the above | `python3 scripts/ios/build_app_ios.py`: it leaves out what is literally in the PC version's program, and puts the app together |
| Before sharing | `python3 scripts/ios/check_app_ios.py` |

To put it on a device of your own by cable: `python3 scripts/ios/xcode_project.py --team <its number>` once, and then `python3 dev/ios/install_ios.py <the device's number>`. `python3 test/ios/files_test.py` checks on the Mac how the app takes the player's files, `python3 test/ios/mods_test.py` what it does with mods, and `python3 dev/ios/menu_pictures.py` draws the start screen's pages.

## Signing

Android only updates an app that was signed with the same key. `scripts\android\build_apk.py` uses the one in `..\release-key` (`sasrt.jks`, its password in `password.txt`, alias `sasrt`). Without that folder it makes a key for testing only.
It also makes and signs the app with the icon of each iOS version that you have, and puts only those signatures in the app (`scripts\android\own_package.py`; why is in `android\README.md`). Add other iOS versions once with `python build.py --more-ipa "C:\path\to\other.ipa"`.

Keep a copy of that folder in a second place, and never share it: with it anyone can make an update that your users' devices accept.

## Releasing

`release.json` has the version and the GitHub repository (`"github": "name/repository"`) where the app looks for new versions; empty means that it never looks. That repository's releases have to be public.

1. Raise the version, such as 1.0 to 1.1, and run `python build.py`. It stops when anything of the game is in the app.
2. Make a release on GitHub with the tag `v1.1`, `build\apk\sasrt.apk` (as `Transformed-Mobile-v1.1.apk`; the app takes any name that ends in .apk) as its only file, and what is new as its text. The source that the GPL asks for is this repository, so push it first. The app shows the part under the heading `## What is new`.

`python scripts\make_source.py` packs the source by itself, with the changes to Re-Transformed as patches; a release does not need it.

`python dev\publish.py` puts the two local histories (this folder and Re-Transformed) together in `build\github`, as they go to GitHub.

`dev\android\update_test.py` plays GitHub's part, to try an update in the emulator first, and the reports of known problems.

## Trying things out

| Command | What |
|---|---|
| `python dev\android\run_game.py <name> <seconds> [--race]` | Runs the game in the emulator without the app and makes a sheet of pictures |
| `python dev\android\put_app.py` | Builds what changed and installs the app in the emulator |
| `python dev\android\play.py <name> <steps>` | Taps and swipes through the app, with a picture after each step |
| `python dev\android\parity.py <name> [--phone]` | Holds frames of each track still, draws them the port's way and the original's, and tells how much the two differ |
| `python dev\android\missing.py <name>` | Finds what a track hides although it is in sight, from pictures of `parity.py` (see `guest/include/SlAlwaysDrawn.h`) |
| `python dev\android\parity_runs.py <run> <run>` | Compares the start line pictures of two such runs: what a setting of the whole run changes, such as a texture format |
| `python dev\android\packs.py list <pc or ios> <pack>` | Shows what is in one of the game's packs |
| `python dev\check_words.py` | Checks the start screen's texts in all languages |
| `python dev\android\ios_versions.py <file.ipa> [...]` | On a phone: the buttons and the pause menu out of several iOS versions, in the game |
| `python dev\android\check_android_versions.py` | Lists what the app calls that the oldest Android it runs on doesn't have |
| `python test\art_test.py` | What the app makes out of the game's files: the same as it should be, bit for bit |
| `python test\sound_test.py`, `movie_test.py`, `swipe_test.py` | The sound engine, the movies and the swipes on the touch buttons |
| `python test\android\old_processor_test.py` | A race as on a processor without the newer instructions for threads |
| `python test\sort_test.py` | The game's `qsort` against Windows' own: the same order for items that compare equal |

They all use the emulator, unless `ANDROID_SERIAL` names another device. How each part works is in the `README.md` of `host`, `guest`, `android` and `ios`; what was measured and why things are as they are is in `NOTES.md` (in Dutch).
