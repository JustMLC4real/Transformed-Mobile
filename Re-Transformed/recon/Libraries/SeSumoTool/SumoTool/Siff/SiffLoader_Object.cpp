// The object chunk is an object definition library: linking registers it with the load set's
// object definition manager (when there is a load set); unlinking takes it out again.
#include "ObjectLoader.h"
#include "SiffLoader.h"
#include "ObjectDefManager.h"
#ifdef SASRT_MOBILE
#include <string.h>
#include "HudOverlay.h"
#include "ScreenEdges.h"
#include "SiffScreenFit.h"
#endif

void ObjectLoader::Link(char* data, unsigned int, bool, void* loadSet, const char* name) const
{
	if (loadSet != 0)
	{
		static_cast<SiffLoadSet*>(loadSet)->m_objectDefs.RegisterObjectDefLibrary(reinterpret_cast<Siff::Object::Header*>(data), static_cast<SiffLoadSet*>(loadSet));
#ifdef SASRT_MOBILE
		const Siff::Object::Header* const library = reinterpret_cast<Siff::Object::Header*>(data);  // not in the original
		HudOverlay::ObjectsLoaded(library, static_cast<SiffLoadSet*>(loadSet));
		if (!HudOverlay::IsRaceHud(library))
		{
			const bool isMobile = name != 0 && strcmp(name, SiffScreenFit::kMobileFile) == 0;
			ScreenEdges::ObjectsLoaded(library, static_cast<SiffLoadSet*>(loadSet), isMobile ? SiffScreenFit::MobileScale() : 1.0f);
		}
#endif
	}
}

void ObjectLoader::Unlink(char* data, unsigned int, void* loadSet) const
{
	if (loadSet == 0)
	{
		return;
	}
#ifdef SASRT_MOBILE
	HudOverlay::Unloaded(static_cast<SiffLoadSet*>(loadSet));  // not in the original
#endif
	static_cast<SiffLoadSet*>(loadSet)->m_objectDefs.UnregisterObjectDefLibrary(reinterpret_cast<Siff::Object::Header*>(data));
}
