// clang-format off
// The game's sound. The game was made with Wwise, a sound engine that is bought and that isn't there for this port;
// this is a player of our own for the same files (Data/sound/*.pck), which does what the game's calls to Wwise ask for.
//
// The words of Wwise that everything here uses:
//   package        a .pck file: sound banks, and sounds that are read while they play ("streamed")
//   sound bank     objects that say how things sound, and the shorter sounds themselves; the game loads and unloads them
//   event          what the game posts ("Play_FE_Select"). An event has actions: play, stop, pause, ... a node
//   node           a sound, or a container that chooses among its children: at random, in turn, by a switch.
//                  Nodes form trees, and whatever is set on a node counts for all below it: volumes add up in decibels
//   bus            a second tree, as on a mixing desk: every sound goes through one bus and all those above it
//   game object    something in the game that makes sound: a car, a pick-up. It has a place, and values of its own
//   RTPC           a value that the game keeps setting (speed, a slider in the menu); curves turn it into a volume, a
//                  pitch ("real-time parameter control")
//   switch, state  a choice that the game sets: a switch for one game object (the ground under the car), a state for
//                  everything (in the menu or in a race)
//   attenuation    the curves that say how a sound gets softer and duller with the distance
//   segment        a piece of music with an entry and an exit, on which the pieces are joined; it has beats and bars
//   playing id     one post of an event, up to the end of the last sound that came from it
// Everything has an Id, which is the hash of its name: the names themselves aren't in the files.
//
// The files here, each building on those before it:
//   curve, ramp                       how one value follows from another, and fades
//   ima_adpcm, vorbis_decoder         the two kinds of compressed sound (block_decoder: what they have in common).
//                                     Vorbis has vorbis_setup, vorbis_codebook, inverse_mdct and bit_reader as well
//   codebooks_file                    gets what every Vorbis sound needs out of the game's program
//   wave, pitched_reader              a sound of the game's files, and playing it at any pitch
//   objects                           what is in the sound banks
//   library                           all packages together; bank_reader, node_reader and byte_reader read the banks
//   game_values                       what the game has set: RTPCs, switches, states, places
//   buses, reverb, low_pass, limiter  the mixing desk and its effects
//   playing, playlist_walk            what is playing at this moment
//   engine, engine_*                  all of it together: takes the game's calls and makes the sound, buffer by buffer
// and those that belong to Android and the game:
//   output                            to the speaker, by AAudio
//   game_calls, movie_calls           the functions that the game calls (game_sound: what these two share)
//   menu_sound                        the start screen's music and sounds
// test/sound_test.py checks all but those last ones.
// clang-format on
#pragma once
#include <cstdint>

namespace sound
{
	using Id = uint32_t;

	const Id kAllObjects = 0xffffffff;

	const int kSampleRate = 48000;
	const int kBufferFrames = 512; // a frame is one sample for each channel
	// In milliseconds. The original takes one of its buffers of 1024 frames for it, as recordings of it show.
	const float kQuickestStop = 1024 * 1000.f / kSampleRate;

	Id Hash(const char* name); // of a name in Wwise; upper and lower case are the same
	int64_t ToFrames(double milliseconds);
	float ToGain(float decibels);
	float ToDecibels(float gain);
} // namespace sound
