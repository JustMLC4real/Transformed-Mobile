# The iOS app

What only iOS has. The game itself, and what takes the place of Windows, are the same as on Android: `../guest` and `../host`.
`BUILDING.md` tells how it is built, and `NOTES.md` (in Dutch) what was measured.

| Folder | Subject |
|---|---|
| `native/` | the app: its window (`app`, `game_screen`), fingers, `pads`, tilting, and what is shown over the game (`readout`, `test_overlay`) |
| `native/menu/` | the start screen's pages, drawn as the Android app draws them |
| `native/launcher/` | what those pages do: choosing files, the save, the log, a report, a new version, the icon |
| `native/files/` | takes the player's files, in a folder or packed, and keeps what the game needs; also those of a mod |
| `native/mods/` | the mods: what GameBanana has for this game, getting one, and which are on |
| `justmtl/` | JustMTL, the renderer: Direct3D's side is JustVK's (`../host/justvk`), with Metal under it instead of Vulkan |

`Info.plist` tells iOS about the app. Its texts, credits and icon come from the Android app (`../android`), so that there is one
of each; the few texts that only iOS has are in `scripts/ios/menu_words.py`.
