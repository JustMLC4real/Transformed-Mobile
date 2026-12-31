# The app: the start screen, and the window of the game

Transformed Mobile runs the PC version of Sonic & All-Stars Racing Transformed on Android. This folder is its app,
"Transformed", in Java without any library. The game itself is native code; `../host/README.md` tells about that.

## The icon

The app comes without any of the game's files. All of those are the player's own: a copy of the PC version, and the
`.ipa` file of the iOS version. That goes for the app's icon and the look of its menus too. Before those files are there
the app has a plain look and a plain icon.

Android lets no app change its icon. It can only be replaced by another app of the same name that the same maker signed,
as with an update. The maker's key can't be on the device, and the icon can't be in the app. But for all players with
the same iOS version, the app with the icon in it is the same to the last bit. So:

1. While building, `../scripts/android/own_package.py` makes that app too, out of the builder's own `.ipa`, and signs it. Only the
   signature goes into the app that players download (`assets/signatures/`, by the checksum of the icon).
2. On the device `OwnPackage` makes the same app out of the running one and the player's icon, and puts the signature in.
   The signature fits nothing else, so nobody can use it for anything else.
3. `IconTaker` has Android replace the app by that. The files, the progress and the settings stay. From Android 12 on
   this goes without a question. The app closes; the player opens it again. Without this the player can't go on: each
   start ends at it, until the app that runs is the one with the icon.

Android wants a switch to be turned on before an app may install something. The player gets that before the copying
starts, as nobody may be there any more at the end of it.

With an iOS version whose icon the builder did not have there is nothing to install, and the app keeps its plain icon.
All else is the same.
`Own.isRunning` says whether the app has the player's icon.

## From the first start to playing

1. `LauncherActivity` starts and shows the start screen (`MenuView`). Without the game's files it opens at Files.
2. The player chooses the two versions: a folder, a file, or something packed. `GameFiles.look` sees whether they are
   good (`Supply`, `PcVersion`, `IosVersion`).
3. `FileCopier` copies the files. As soon as enough is there it has `Art` (native code) make the look of the menus, the
   touch buttons and the race screen, and `Sounds` the menu's sound. The start screen takes on that look at once.
4. `IconTaker` gives the app the icon of the player's iOS version.
5. The first time, the start screen offers a test: the game drives a race by itself, and `FrameRates` says which level
   of the picture suits the device.
6. Play: `GameStarter` starts `GameActivity` with the settings as text (`Options.environment`). It runs in a process of
   its own, so that every start is a fresh one. It unpacks the translated game once (`GameParts`, `Image`), starts it,
   and passes on fingers, keys and controllers (`GamePads`).

Another iOS version may not have the buttons as `Art` expects them. Then the game has those of the Windows version
(`Art.lacksTouch`), and the page Files says so.

After an update of the app, step 3 makes anew what the new version makes in another way, out of the files on the device.

## Which class does what

| Package | Classes | Subject |
|---|---|---|
| `nl.sasrt` | `LauncherActivity` | the start screen's activity. Its work is divided over `FileIntake`, `IconTaker`, `GameStarter`, `SaveTransfer`, `UpdateOffer`, `InstallPermission` and `MenuMusic` |
| `menu` | `MenuView`, `MenuPage` | the start screen; its pages are `HomePage`, `SettingsPage`, `TestPage`, `ModsPage`, `ModPage`, `FilesPage`, `CopyingPage`, `CreditsPage` and `QuestionPage` |
| | `MenuTouch`, `MenuKeys`, `MenuItems`, `MenuScroll` | what fingers, keys and pads do there |
| | `MenuPainter`, `Parts`, `Pictures`, `Letters`, `MenuLayout` | how it is drawn, and where; `SlotMachine` is the game's own, to pass the time |
| `settings` | `Options`, `SettingList`, `LanguageChoice`, `DeviceTest`, `FrameRates` | the settings, and what the test says of them |
| `files` | `GameFiles`, `FileCopier`, `Supply`, `ZipReader`, `Archive`, `Packs` | the player's files: finding, checking and copying them |
| | `Art` | the look out of those files |
| | `SaveFile` | the player's progress, as a file that the PC version knows too |
| | `ModFiles` | which files of a mod the game can use, and where they go |
| `mods` | `Mods`, `Mod`, `ModShop`, `ModLibrary` | what GameBanana has for this game, getting a mod, and which are on |
| `sound` | `Sound`, `Sounds`, `SoundPackage`, `CodeBooks` | the start screen's sound, out of the same files |
| `install` | `Own`, `OwnPackage`, `ApkMaker`, `IconFile` | the app with the icon of the player's iOS version |
| | `Updater`, `Release`, `AppInstaller` | new versions of the app |
| `game` | `GameActivity`, `GamePads`, `GameParts`, `Image` | the game's window, and the translated game |
| `common` | `Words` | all texts, in every language. The code asks for them in English: `say("PLAY")`; `python dev/check_words.py` looks whether all is there |
| | `Lying`, `SystemBars` | the picture always lies on its side; Android's bars are hidden |
| | `SafeFiles`, `Bytes` | writing a file whole or not at all; numbers in the game's files |

A method that is `native` is in `native`: `game_screen.cpp` (`GameActivity`), `archive.cpp` (`Archive`), `art.cpp`
(`Art`) and `../host/sound` (`Sound`). The two sides find each other by the names of the package, the class and the method:
change those on both.

## The native side

What of the native code is only for Android; the rest is in `../host`.

| Folder | Subject |
|---|---|
| `native/` | the game's screen (`game_screen`), steering by `tilt`, the player's packed files (`archive`), a graphics driver of the player's own (`player_driver`), the test of the graphics chip (`chip_service`), and what a frame costs, told to Android (`performance_hints`) |
| `dxvk/` | what is built into DXVK, the renderer from before, which can still be chosen: its window (`wsi_android`), and what many drivers lack (`vk_compat`, `vk_empty_slots`) |

## Where files are kept

| Where | What |
|---|---|
| the app's folder on the shared storage (`Android/data/<app>/files`) | the PC version's files, in `Data/` and the program beside it |
| the same | `mods/`: a folder for each mod, with what it changes in `Data/`, and `mods.json`, which says which are on |
| the app's private folder (`getFilesDir`) | `menu/` and `sound/` for the start screen; `ios/` (with the icons), `touch_ios.tex` and `*_ios.bin` for the touch buttons and the race screen; `menu_made.N` and `touch_made.N`, which say that those are whole, and of which version |
| the same | `save/ast_save.bin`, the progress, and `save_before.bin`, the one before the last that was loaded; `test.txt`, what the test found |
| the same | `game.so`, `game.so.map` and `shaders/`, unpacked out of the app once for each version (`unpacked`) |
| the app's preferences (`menu`) | the settings |
| the cache folder | only what is being made or fetched |

A file that is being written has another name until it is whole (`SafeFiles`).
