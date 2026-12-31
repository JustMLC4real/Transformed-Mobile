// Not in the original: files of the player's mods go before the game's own (guest/src/Mods.cpp).
#pragma once

class SlFileSystem;
class SlFileSystemDefault;

// Makes the mods that the start screen chose (SASRT_MODS) known to the game's file library. Called by SeApp.cpp once the
// files that lie loose in the game's folder are known.
void AddMods(SlFileSystemDefault* loose);

// The library asks its newest file system first. The packs come after the mods, so it has to know which one stays on top.
bool IsMods(const SlFileSystem* files);
