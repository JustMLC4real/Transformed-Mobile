// The start screen's sound: the game's own menu music and menu sounds, by the same engine as the game's, in the start
// screen's process.
#pragma once
#include <string>

// gameFolder: where the sound files are; it stays silent as long as they aren't there. optionsFolder: where options.txt
// is.
void StartMenuSound(const std::string& gameFolder, const std::string& optionsFolder);
void StopMenuSound();
void ForgetMenuSound(); // stops it, and lets go of the memory that it takes

void TurnMenuMusic(const std::string& name);  // a state of the game's FE_Music, or "Loading": the whole loading music
void MakeMenuSound(const std::string& event); // one of the game's events, to be played once
