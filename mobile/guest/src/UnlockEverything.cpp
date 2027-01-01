// Opens the characters with their mods, the tracks and mirrored tracks, the grands prix, the game modes, the World Tour
// and the All-Star difficulty. The trophies, stars and times stay as they were earned.
//
// The game would write all this into the player's save as if it had been earned. So the app gives it a save of its own
// (GameActivity.java), and the player's progress is as it was once the setting is off again.
//
// The Yogscast character stays away: whether an expansion is there is another question than whether it is open
// (ISteamApps in steam_api.h).
#include "UnlockEverything.h"
#include "Mods.h"
#include "Libraries/Race/Source/Frontend/cASNProfile.h"
#include "Libraries/Race/Source/Frontend/cGameDatabaseHelpers.h"
#include "Libraries/Race/Source/GameConfig.h"
#include "Libraries/Race/Source/GameDatabase.h"
#include <stdlib.h>
#include <string.h>

void UnlockEverything(cASNProfile& profile)
{
	OpenRacerOfMods();
	static const char* const s_wanted = getenv("SART_UNLOCKALL");
	if (s_wanted == 0 || strcmp(s_wanted, "1") != 0)
	{
		return;
	}
	for (unsigned int i = 0; i < GameDatabase::m_uNumRacers; ++i)
	{
		RacerInfo& racer = GameDatabase::m_pRacerInfo[i];
		racer.m_unlocked = true;
		racer.m_unlockedMods = RacerInfo::kMod_All;
	}
	for (unsigned int i = 0; i < GameDatabase::m_uNumTracks; ++i)
	{
		TrackInfo& track = GameDatabase::m_pTrackData[i];
		track.m_unlocked = true;
		track.m_mirrorUnlocked = true;
	}
	for (unsigned int i = 0; i < GameDatabase::m_uNumGPS; ++i)
	{
		GameDatabase::m_pGPInfo[i]->m_unlocked = true;
	}
	for (unsigned int i = 0; i < GameDatabase::m_uNumEvents; ++i)
	{
		GameDatabase::m_pEventData[i].m_unlocked = true;
	}
	for (unsigned int i = 0; i < GameDatabase::m_uNumWTChapters; ++i)
	{
		WTChapterInfo& chapter = *GameDatabase::m_pWTChapterInfo[i];
		chapter.m_unlocked = true;
		for (unsigned int node = 0; node < chapter.m_numNodes; ++node)
		{
			chapter.m_nodes[node].m_unlocked = true;
		}
	}
	profile.m_allStarClass = 1;
}
