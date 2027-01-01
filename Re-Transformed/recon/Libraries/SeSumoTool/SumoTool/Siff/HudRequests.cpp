#include "HudRequests.h"
#include "HudOverlay.h"
#include "ObjectEntry.h"
#include "ObjectManager.h"
#include "SceneEntry.h"
#include "SceneManager.h"
#include <algorithm>
#include <stddef.h>
#include <string.h>

namespace HudRequests
{
	namespace
	{
		enum Kind
		{
			kKind_Move,
			kKind_Shown,
			kKind_Text,
			kKind_Picture,
			kKindCount
		};

		struct Request
		{
			unsigned int m_order;  // 0: not asked
			unsigned int m_part;
			Kind m_kind;
			unsigned int m_names[3];  // key frames; or a text or a picture, and its scene
			PLAYBACKTYPE m_type;
			int m_loops;
			float m_share;
			bool m_held;
			bool m_on;
			bool m_children;  // the parts inside go along
			CStringGenerator* m_pGenerator;
		};

		const Siff::Object::Header* s_hud;
		std::vector<Request> s_requests;  // kKindCount for each of the HUD's parts
		unsigned int s_order;
		int s_unnoted;

		// the place for what is asked of the part now, or 0
		Request* Note(unsigned int part, Kind kind)
		{
			const Siff::Object::TableEntry* const entry = s_hud != 0 && s_unnoted == 0 ? HudOverlay::FindEntry(s_hud, part) : 0;
			if (entry == 0)
			{
				return 0;
			}
			Request& request = s_requests[(entry - s_hud->m_pEntries) * kKindCount + kind];
			memset(&request, 0, sizeof(request));
			request.m_order = ++s_order;
			request.m_part = part;
			request.m_kind = kind;
			return &request;
		}

		bool IsEarlier(const Request& first, const Request& second)
		{
			return first.m_order < second.m_order;
		}

		void RepeatMove(const Request& request, bool isDone)
		{
			if (request.m_held)
			{
				g_scene_manager.SetObjectKeyframeByHash(request.m_part, request.m_names[0], request.m_names[1], request.m_share, request.m_children);
			}
			else if (isDone && request.m_loops != -1)
			{
				g_scene_manager.SetToKeyframe(request.m_part, request.m_names[2], request.m_children);
			}
			else
			{
				g_scene_manager.PlayObjectAnimByHash(request.m_part, request.m_names[0], request.m_names[1], request.m_names[2],
					request.m_type, request.m_loops, request.m_children);
			}
		}

		void RepeatShown(const Request& request)
		{
			if (request.m_on)
			{
				g_scene_manager.ShowObject(request.m_part, request.m_children);
			}
			else
			{
				g_scene_manager.HideObject(request.m_part, request.m_children);
			}
		}

		void RepeatText(const Request& request)
		{
			if (request.m_names[0] == 0)
			{
				g_scene_manager.ChangeTextObjectString(request.m_part, request.m_pGenerator);
			}
			else if (request.m_names[1] != 0)
			{
				g_scene_manager.ChangeTextObjectString(request.m_part, request.m_names[0], request.m_names[1]);
			}
			else
			{
				g_scene_manager.ChangeTextObjectString(request.m_part, request.m_names[0]);
			}
		}

		void RepeatPicture(const Request& request)
		{
			if (request.m_names[1] != 0)
			{
				g_scene_manager.SetNewTexture(request.m_part, request.m_names[0], request.m_names[1]);
			}
			else
			{
				g_scene_manager.SetNewTexture(request.m_part, request.m_names[0]);
			}
		}

		void CollectParts(CToolTreeNode* node, const CSceneEntry* scene, std::vector<CObjectEntry*>& parts)
		{
			if (node == 0)
			{
				return;
			}
			CollectParts(node->m_pSmaller, scene, parts);
			CObjectEntry* const object = static_cast<CObjectEntry*>(node);
			if (object->m_pScene == scene)
			{
				parts.push_back(object);
			}
			CollectParts(node->m_pBigger, scene, parts);
		}

		// what an object is doing: its members from the state to the count of its loops
		const size_t kDoingSize = offsetof(CObjectEntry, m_layer) - offsetof(CObjectEntry, m_state);
	}

	struct KeptScene::Part
	{
		unsigned int m_name;
		const Siff::Object::TableEntry* m_pEntry;
		CurrentKeyFrameState m_state;
		char m_doing[kDoingSize];
		unsigned int m_overrideType;
		bool m_shown;
		bool m_animating;
		bool m_inRenderQueue;
		bool m_inActiveList;
		bool m_locked;
		bool m_paused;
	};

	void SetHud(const Siff::Object::Header* library)
	{
		s_hud = library;
		s_requests.clear();
		if (library != 0)
		{
			s_requests.resize(library->m_count * kKindCount);
		}
		Clear();
	}

	void Clear()
	{
		if (!s_requests.empty())
		{
			memset(&s_requests[0], 0, s_requests.size() * sizeof(Request));
		}
		s_order = 0;
	}

	void NotePlay(unsigned int part, unsigned int from, unsigned int to, unsigned int next, PLAYBACKTYPE type, int loops, bool children)
	{
		Request* const request = Note(part, kKind_Move);
		if (request != 0)
		{
			request->m_names[0] = from;
			request->m_names[1] = to;
			request->m_names[2] = next;
			request->m_type = type;
			request->m_loops = loops;
			request->m_children = children;
		}
	}

	void NoteHold(unsigned int part, unsigned int from, unsigned int to, float share, bool children)
	{
		Request* const request = Note(part, kKind_Move);
		if (request != 0)
		{
			request->m_held = true;
			request->m_names[0] = from;
			request->m_names[1] = to;
			request->m_share = share;
			request->m_children = children;
		}
	}

	void NoteShown(unsigned int part, bool shown, bool children)
	{
		Request* const request = Note(part, kKind_Shown);
		if (request != 0)
		{
			request->m_on = shown;
			request->m_children = children;
		}
	}

	void NoteText(unsigned int part, unsigned int text, unsigned int scene)
	{
		Request* const request = Note(part, kKind_Text);
		if (request != 0)
		{
			request->m_names[0] = text;
			request->m_names[1] = scene;
		}
	}

	void NoteText(unsigned int part, CStringGenerator* generator)
	{
		Request* const request = Note(part, kKind_Text);
		if (request != 0)
		{
			request->m_pGenerator = generator;
		}
	}

	void NotePicture(unsigned int part, unsigned int picture, unsigned int scene)
	{
		Request* const request = Note(part, kKind_Picture);
		if (request != 0)
		{
			request->m_names[0] = picture;
			request->m_names[1] = scene;
		}
	}

	Unnoted::Unnoted()
	{
		++s_unnoted;
	}

	Unnoted::~Unnoted()
	{
		--s_unnoted;
	}

	KeptScene::KeptScene(unsigned int scene)
	{
		std::vector<CObjectEntry*> objects;
		CollectParts(g_object_manager.m_tree.m_pRoot, g_scene_manager.m_scenes.Find(scene), objects);
		m_parts.resize(objects.size());
		for (size_t i = 0; i < objects.size(); ++i)
		{
			const CObjectEntry& object = *objects[i];
			Part& part = m_parts[i];
			part.m_name = object.m_key;
			part.m_pEntry = object.m_pTableEntry;
			part.m_state = object.m_state;
			memcpy(part.m_doing, &object.m_state, kDoingSize);
			part.m_overrideType = object.m_overrideType;
			part.m_shown = object.m_shown;
			part.m_animating = object.m_animating != 0;
			part.m_inRenderQueue = object.m_inRenderQueue != 0;
			part.m_inActiveList = object.m_inActiveList != 0;
			part.m_locked = object.m_locked != 0;
			part.m_paused = object.m_paused;
		}
	}

	KeptScene::~KeptScene()
	{
	}

	const KeptScene::Part* KeptScene::Find(unsigned int name) const
	{
		size_t from = 0;
		size_t to = m_parts.size();
		while (from < to)
		{
			const size_t middle = (from + to) / 2;
			if (m_parts[middle].m_name < name)
			{
				from = middle + 1;
			}
			else
			{
				to = middle;
			}
		}
		return from < m_parts.size() && m_parts[from].m_name == name ? &m_parts[from] : 0;
	}

	void KeptScene::Repeat() const
	{
		const Unnoted unnoted;
		std::vector<Request> asked;
		for (size_t i = 0; i < s_requests.size(); ++i)
		{
			if (s_requests[i].m_order != 0)
			{
				asked.push_back(s_requests[i]);
			}
		}
		std::sort(asked.begin(), asked.end(), IsEarlier);
		for (size_t i = 0; i < asked.size(); ++i)
		{
			const Part* const old = Find(asked[i].m_part);
			switch (asked[i].m_kind)
			{
			case kKind_Move:
				RepeatMove(asked[i], old == 0 || !old->m_animating);
				break;
			case kKind_Shown:
				RepeatShown(asked[i]);
				break;
			case kKind_Text:
				RepeatText(asked[i]);
				break;
			default:
				RepeatPicture(asked[i]);
				break;
			}
		}
	}

	void KeptScene::GiveBack() const
	{
		Repeat();
		for (size_t i = 0; i < m_parts.size(); ++i)
		{
			const Part& part = m_parts[i];
			CObjectEntry* const object = g_object_manager.GetSmObject(part.m_name);
			if (object == 0)
			{
				continue;
			}
			if (object->m_pTableEntry != part.m_pEntry)
			{
				// another HUD's part of the same name: what the game sets itself goes along, but for the place
				const unsigned int kGoesAlong = OverrideType_Colour | OverrideType_Scale | OverrideType_Rotation;
				const unsigned int type = part.m_overrideType & kGoesAlong;
				if ((type & OverrideType_Colour) != 0)
				{
					object->m_state.m_colour = part.m_state.m_colour;
				}
				if ((type & OverrideType_Scale) != 0)
				{
					object->m_state.m_scaleX = part.m_state.m_scaleX;
					object->m_state.m_scaleY = part.m_state.m_scaleY;
				}
				if ((type & OverrideType_Rotation) != 0)
				{
					object->m_state.m_rotation = part.m_state.m_rotation;
				}
				object->SetOverrideType(static_cast<OverrideType>(type));
				continue;
			}
			memcpy(&object->m_state, part.m_doing, kDoingSize);
			object->m_overrideType = part.m_overrideType;
			object->m_shown = part.m_shown;
			object->m_animating = part.m_animating;
			object->m_locked = part.m_locked;
			object->m_paused = part.m_paused;
			if (part.m_inActiveList)
			{
				object->AddToActiveList();
			}
			else
			{
				object->RemoveFromActiveList();
			}
			if (part.m_inRenderQueue)
			{
				object->AddToRenderQueue(false);
			}
			else
			{
				object->RemoveFromRenderQueue(false);
			}
			object->m_dirty = 1;
			object->UpdateRenderProperties();
		}
	}
}
