<div align="center">

# Transformed Mobile

Unofficial Android port of *Sonic & All-Stars Racing Transformed* by JustMLC, based on [Re-Transformed](https://github.com/Tyaap/Re-Transformed) by Tyaap

<a href="https://github.com/JustMLC4real/Transformed-Mobile/releases/latest"><img height="28" alt="Download the latest version" src="https://img.shields.io/badge/Download-latest%20version-1a73e8?style=for-the-badge&logo=android&logoColor=white"></a>

[![Newest version](https://img.shields.io/github/v/release/JustMLC4real/Transformed-Mobile?label=version&color=1a73e8)](https://github.com/JustMLC4real/Transformed-Mobile/releases/latest) [![Downloads](https://img.shields.io/github/downloads/JustMLC4real/Transformed-Mobile/total?color=1a73e8)](https://github.com/JustMLC4real/Transformed-Mobile/releases) ![Android 9 or newer, Vulkan 1.1](https://img.shields.io/badge/Android%209%2B-Vulkan%201.1-3ddc84?logo=android&logoColor=white) [![GPL 3](https://img.shields.io/badge/license-GPL%203-555)](LICENSE.txt)

![Sonic's car, about to leave the start line on Ocean View](mobile/docs/race.jpg)

</div>

> [!NOTE]
> This page is about version 2.0, which is not out yet. The newest version to download is 1.15: that one needs Android 11, Vulkan 1.3 and also your own copy of the iOS version.

## What you need

- A 64-bit phone or tablet with Android 9 or newer and Vulkan 1.1, and about 8 GB of free space
- Your own copy of the PC version (Steam): the tracks, cars, sound and movies come from it
- Optional: your own copy of the iOS version (an `.ipa` file), for its touch buttons, race screen and icon

There are no game files here, and none in the app.

## Installing

1. Put your copy on your phone, for instance in Downloads. A folder, `.zip`, `.7z` or `.rar` is fine.
2. Install the app, open it and choose it.
3. Press **Start copying** and wait: it copies 6 to 8 GB.
4. The app then replaces itself by one with the icon of your own version of the game, and closes. Open it again and play.

New versions come through the app itself. Your files, settings and saves stay.

## What is in it

- Touch controls from the iOS version or the Windows version, or steering by tilting; you can move the buttons and change their size
- Controllers, with vibration and buttons of your own choice; when you play by touch, the phone itself vibrates
- The game can be on an SD card
- Five picture levels, from Very low to Ultra, and a test that tells which one fits your device
- The DLC that comes with the PC version: Outrun Bay, Metal Sonic and Ryo Hazuki
- You can load your save from the PC version, export it again, or delete it to start over
- JustVK, a renderer made for this game: faster and lighter than DXVK, which is still there to choose
- A graphics driver of your own, such as Turnip
- Racing together: up to ten players with this app in the same Wi-Fi network, or over the internet. The server for the internet is in `mobile/server`, for whoever wants to run one. What it knows about you is in [Privacy](mobile/PRIVACY.md)
- Settings for quick start, unlocking everything, an FPS counter and a limit of 30 frames a second

## Something wrong?

Press **SAVE LOG** at the top left of the start screen, and then **REPORT A PROBLEM**. It fills in your phone and version for you. You can also [open an issue](https://github.com/JustMLC4real/Transformed-Mobile/issues) yourself.

<details>
<summary><b>More about installing</b></summary>

iOS versions 1.1, 1.7 and 2.0 were tried. Another iOS version should work too. If the app does not know its icon, you get that of the PC version. If its touch buttons are different, you get those of the Windows version.

The app leaves your own copies as they are, unless you choose under Files to have them deleted while it copies. That way it needs less space.

Under Files you can also move the game to an SD card, and back.

**Another graphics driver**: Settings, General, Graphics driver. Choose the `.zip` as you downloaded it. If the game does not get going with it, the app goes back to the driver of your device. A phone without Vulkan 1.1 may run the game this way.

</details>

<details>
<summary><b>Controls</b></summary>

| | Mobile (default) | Windows |
|---|---|---|
| Throttle | automatic | automatic |
| Steer | wheel, comes to where the thumb lands | wheel, stays in place |
| Drift and brake | hold the large button | hold its button |
| Stunts | flick on the large button | drag its own button |
| Items | tap; swipe up or down to throw forwards or backwards | tap; steer up or down |
| Pause | button top right, or Android's back | button, or Android's back |

In the app, under Settings, General, you can choose a fixed or a moving wheel for both, or steer by tilting your device.
*Inverted flight* and *inverted stunts* mean the same in every menu; the Windows version's stunt setting said the opposite of what it did.

</details>

<details>
<summary><b>Picture levels</b></summary>

| Level | 3D resolution | Meant for |
|---|--:|---|
| Very low | 35% | devices on which Low is too slow: a coarse picture, with only the shadows of the track itself |
| Low | 60% | lighter devices, or long play on one charge |
| Medium | 75% | smooth, even when the device gets hot |
| **High** (default) | 100% | native resolution, with the PC version's graphics |
| Ultra | 100% | Re-Transformed's better shadows, reflections and filtering, for the fastest devices |

Buttons and texts always stay at full resolution. The game never changes the level by itself.

</details>

<details>
<summary><b>Performance</b></summary>

The port is mainly tested and optimised on **Mali** (a Mali-G720 MC8 at 2772×1272). Other graphics chips should work, but have had far less testing.

| On that device, High, native resolution | Frames a second |
|---|--:|
| All twenty tracks, device cool, limit at 60 | about 60 |
| The heaviest tracks, no limit | 65 to 71 |
| The heaviest tracks, after 3 minutes at 40 °C or more | 40 to 57 |

What makes the difference is mostly lighting in one pass instead of four, shadows filtered at half size with exact edges, half precision where the game asks for it, and fewer full-screen passes and waits in DXVK. None of it lowers the picture's quality.

</details>

<details>
<summary><b>What does not work</b></summary>

- Leaderboards, and racing against players on Steam.
- The Yogscast DLC (Simon), which is sold separately.
- Everything the iOS version sold, such as buying All-Star moves, is left out.

</details>

<details>
<summary><b>Building it yourself</b></summary>

See [BUILDING.md](mobile/BUILDING.md). It builds on Windows, and also asks for your own copies of both versions.

| Path | What |
|---|---|
| `Re-Transformed\` | The game's source, by Tyaap, with this port's changes |
| `mobile\guest\` | What that source needs to compile for a phone: headers, runtime, additions to its drawing, and a few replaced files |
| `mobile\host\` | What takes the place of Windows, for Android and iOS alike: loader, Windows calls, sound, movies, graphics, and what is made out of your files |
| `mobile\android\` | Only for Android: the start screen, installer and updater (Java), and what the app does with the phone |
| `mobile\ios\` | Only for iOS: the app, and the renderer for Metal |
| `mobile\scripts\`, `build.py` | The build |
| `mobile\dev\`, `test\` | Tools to try things out with, and tests |

In the last three, what is only for one system is in a folder `android` or `ios`.

</details>

## Credits

- JustMLC: the Android port.
- [Tyaap](https://github.com/Tyaap/Re-Transformed): Re-Transformed, without which this would not exist. Used with permission, without its third-party upscalers.
- [DXVK](https://github.com/doitsujin/dxvk), [jxrlib](https://github.com/4creators/jxrlib), [libarchive](https://github.com/libarchive/libarchive) and [XZ Utils](https://github.com/tukaani-project/xz).
- SEGA and Sumo Digital made the game. This project is not made, approved or supported by them. *Sonic* is a trademark of SEGA.

## Licence

GPL 3, see [LICENSE.txt](LICENSE.txt). The libraries have their own licences, which are in the app.
