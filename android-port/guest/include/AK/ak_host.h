// The host's sound functions (host/sound/), which the stand-in for Wwise is made of. The h_ in front says that the
// loader looks them up in the host. Part of ak_min.h.
//
// An id is a sum of a name (h_SndHash). A cookie is the game's own pointer, given back with whatever the engine tells;
// 0 means that nothing has to be told. A play is what one h_SndPost or h_SndSequence started.
#pragma once
#include "ak_types.h"

// what the engine has to tell the game; type is an AkCallbackType, the times are in seconds
struct AkTold
{
	AkUInt64 cookie;
	AkUInt32 type, object, play, event;
	AkReal32 beat, bar, grid, offset;
};

extern "C"
{
	// ---- the engine, the files with sounds, and the language of the speech
	int h_SndStart();
	int h_SndPackage(const char* name);
	void h_SndLanguage(const char* name);
	AkUInt32 h_SndHash(const char* name);
	int h_SndBank(AkUInt32 bank, int isLoaded); // gives an AKRESULT

	// ---- for the game's sound thread: carries out the calls since the last time, all together; then takes what is to
	// be told
	void h_SndCommit();
	int h_SndTake(AkTold* told); // 0: nothing left

	// ---- events
	AkUInt32 h_SndPost(AkUInt32 event, AkUInt32 object, AkUInt32 toldTypes, AkUInt64 cookie); // gives the play
	void h_SndSeek(AkUInt32 event, AkUInt32 object, int milliseconds, AkReal32 part); // one of the two; the other is -1
	void h_SndStop(AkUInt32 object);
	void h_SndStopPlay(AkUInt32 play, int fadeMilliseconds);
	void h_SndForget(AkUInt64 cookie, AkUInt32 play);             // tells nothing more to this cookie or of this play
	int h_SndPlaying(AkUInt32 object, AkUInt32* plays, int room); // gives how many there are
	AkUInt32 h_SndEventOf(AkUInt32 play);

	// ---- what the sounds depend on
	void h_SndRtpc(AkUInt32 parameter, AkUInt32 object, AkReal32 value, int isReset);
	void h_SndSwitch(AkUInt32 group, AkUInt32 value, AkUInt32 object);
	void h_SndState(AkUInt32 group, AkUInt32 value);

	// ---- the objects that make sound
	void h_SndObject(AkUInt32 object, int isThere);
	void h_SndPosition(AkUInt32 object, const AkReal32* placeAndFront); // 2 x 3 numbers
	void h_SndObjectListeners(AkUInt32 object, AkUInt32 mask);
	void h_SndObjectScale(AkUInt32 object, AkReal32 scale); // of the distance over which it fades
	void h_SndObjectBlocked(AkUInt32 object, AkUInt32 listener, AkReal32 obstruction, AkReal32 occlusion);
	void h_SndObjectSends(AkUInt32 object, const AkAuxSendValue* sends, AkUInt32 count);
	void h_SndAuxVolume(AkUInt32 bus, AkReal32 volume);

	// ---- the listeners, one for each player
	void h_SndListener(AkUInt32 listener, const AkReal32* frontTopAndPlace); // 3 x 3 numbers
	void h_SndListenerMode(AkUInt32 listener, int isOn, int isSpatial);      // -1: leave that as it is

	// ---- the controllers, which shake by events for the objects that their listener hears
	void h_SndShaker(AkUInt32 player, int isOn, int listener); // -1: leave that as it is

	// ---- sounds put one after the other, and the choice of a line of speech
	AkUInt32 h_SndSequence(AkUInt32 object, AkUInt32 toldTypes, AkUInt64 cookie); // gives the play
	void h_SndSequenceAdd(AkUInt32 play, AkUInt32 node);
	void h_SndSequencePlay(AkUInt32 play);
	void h_SndSequenceClose(AkUInt32 play);
	AkUInt32 h_SndDialogue(AkUInt32 event, const AkUInt32* arguments, AkUInt32 count);
}
