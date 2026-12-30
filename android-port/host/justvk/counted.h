// How long an object of Direct3D lives: as long as the game has a reference to it, or something here uses it.
#pragma once
#include "driver.h"
#include <atomic>
#include <d3d9.h>
#include <mutex>
#include <utility>

namespace justvk
{
	// Whoever does something with the device holds this. The game may do so from any thread.
	extern std::recursive_mutex g_deviceLock;

	typedef std::lock_guard<std::recursive_mutex> Guard;

	class Living
	{
	public:
		virtual ~Living() = default;

		virtual void Hold() { ++m_uses; }

		virtual void Drop()
		{
			if (!--m_uses)
			{
				Guard guard(g_deviceLock);
				delete this;
			}
		}

	private:
		std::atomic<int> m_uses{0};
	};

	// The part that is the same for each of Direct3D's interfaces.
	template <class Interface>
	class Counted : public Interface, public Living
	{
	public:
		HRESULT QueryInterface(REFIID, void** out) override
		{
			*out = nullptr;
			return E_NOINTERFACE;
		}

		ULONG AddRef() override
		{
			const ULONG references = ++m_references;
			if (references == 1)
			{
				Hold();
			}
			return references;
		}

		ULONG Release() override
		{
			const ULONG left = --m_references;
			if (!left)
			{
				Drop();
			}
			return left;
		}

	private:
		std::atomic<ULONG> m_references{0};
	};

	// Something that is used here.
	template <class Object>
	class Held
	{
	public:
		Held() = default;

		explicit Held(Object* object) { Set(object); }

		Held(const Held&) = delete;

		~Held() { Set(nullptr); }

		void Set(Object* object)
		{
			if (object)
			{
				object->Hold();
			}
			if (Object* const old = std::exchange(m_object, object))
			{
				old->Drop();
			}
		}

		Object* Get() const { return m_object; }

		Object* operator->() const { return m_object; }

		explicit operator bool() const { return m_object; }

	private:
		Object* m_object = nullptr;
	};

	// Gives the game a new reference.
	template <class Object, class Interface>
	HRESULT Give(Object* object, Interface** out)
	{
		if (object)
		{
			object->AddRef();
		}
		*out = object;
		return D3D_OK;
	}
} // namespace justvk
