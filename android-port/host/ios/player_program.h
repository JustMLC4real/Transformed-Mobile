// What the app leaves out of the translated game because it is the same, byte for byte, in the PC version's program
// (scripts/take_out_ios.py): it is put back here out of the player's own.
#pragma once
#include <string>

constexpr char kPlayerProgram[] = "ASN_App_PcDx9_Final.exe";

// Whether this is the program that the app needs. Then the key of the game's packs is taken out of it, which host/art reads them
// with.
bool FitsGame(const std::string& program);
bool HasPackKey();

// When the game's library is in the memory, before its first line runs. folder: that of the PC version.
void PutStretchesBack(const std::string& folder);
