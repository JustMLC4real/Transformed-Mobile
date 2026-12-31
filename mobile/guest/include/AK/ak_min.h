// A stand-in for Wwise, Audiokinetic's sound engine: the part of its interface that the game calls, written from those
// calls. None of Wwise itself is here. The sound comes from the port's own player of the game's sound banks, in the
// host (host/sound/), which the functions of ak_host.h reach.
//
// The names and values are Wwise's, as the game's code uses them. Every header of Wwise that the game includes leads
// here.
#pragma once
#include "ak_types.h"
#include "ak_host.h"
#include "ak_files.h"
#include "ak_sound_engine.h"
#include "ak_plugins.h"
