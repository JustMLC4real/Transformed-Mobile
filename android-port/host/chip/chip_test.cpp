#include "chip_test.h"
#include "../d3d9/direct3d.h"
#include "../d3d9/formats.h"
#include "guest.h"
#include "probes.h"
#include "run.h"
#include <algorithm>
#include <fstream>
#include <map>
#include <unistd.h>

namespace
{
	// Each picture is painted so often: some drivers go wrong only now and then, and DXVK makes a better program for
	// what is painted again, a moment later.
	const int kRounds = 6;
	const useconds_t kBetweenRounds = 40000;
	const unsigned kLongestLook = 8; // seconds

	class Result
	{
	public:
		explicit Result(const std::string& path) : m_path(path) {}

		void Trying(const std::string& name) { Write("trying=" + name); }

		void Done() { Write("done"); }

		void Shown() { Write("shown"); }

		void Add(const std::string& name, int wrong)
		{
			int& most = m_wrong[name];
			most = wrong < 0 || most < 0 ? -1 : std::max(most, wrong);
		}

		const std::map<std::string, int>& Wrong() const { return m_wrong; }

	private:
		// (first under another name: the process can end at any moment)
		void Write(const std::string& last) const
		{
			const std::string unfinished = m_path + ".new";
			{
				std::ofstream file(unfinished);
				for (const auto& [name, wrong] : m_wrong)
				{
					file << name << '=' << wrong << '\n';
				}
				file << last << '\n';
			}
			rename(unfinished.c_str(), m_path.c_str());
		}

		const std::string m_path;
		std::map<std::string, int> m_wrong;
	};

	// For testing: a chip that hangs on the marks in the stencil (driver/faults.cpp has the other faults).
	bool IsHangAsked()
	{
		const char* const fault = getenv("SASRT_FAULT");
		return fault && !strcmp(fault, "hang");
	}

	// As the game's own (SlDisplay_Platform.cpp); without a window nothing can be shown.
	IDirect3DDevice9* MakeDevice(IDirect3D9* direct3D)
	{
		D3DPRESENT_PARAMETERS parameters = {};
		parameters.BackBufferWidth = g_window ? g_windowWidth : chip::kSmall;
		parameters.BackBufferHeight = g_window ? g_windowHeight : chip::kSmall;
		parameters.hDeviceWindow = g_window ? reinterpret_cast<HWND>(&g_window) : nullptr;
		parameters.BackBufferFormat = D3DFMT_X8R8G8B8;
		parameters.BackBufferCount = 1;
		parameters.SwapEffect = D3DSWAPEFFECT_DISCARD;
		parameters.Windowed = TRUE;
		IDirect3DDevice9* device = nullptr;
		direct3D->CreateDevice(0, D3DDEVTYPE_HAL, parameters.hDeviceWindow,
			D3DCREATE_HARDWARE_VERTEXPROCESSING | D3DCREATE_MULTITHREADED | D3DCREATE_FPU_PRESERVE, &parameters,
			&device);
		return device;
	}

	// Shows a picture of 64 colours for as long as the app needs to look (ChipScreen.java), which ends the process
	// then. false: the window takes no picture.
	bool ShowPicture(chip::Painter& painter)
	{
		const int kFrames = 8; // (all the pictures that the window has)
		const useconds_t kBetweenFrames = 16000;
		IDirect3DDevice9* const device = painter.Device();
		const u32 shownBefore = g_framesOnScreen ? g_framesOnScreen() : 0;
		for (int frame = 0; frame < kFrames; ++frame)
		{
			// (straight into the window's picture, as the game ends each of its frames)
			chip::Held<IDirect3DSurface9> window;
			device->GetBackBuffer(0, 0, D3DBACKBUFFER_TYPE_MONO, window.Out());
			device->BeginScene();
			painter.PaintColours(window);
			device->EndScene();
			device->Present(nullptr, nullptr, nullptr, nullptr);
			usleep(kBetweenFrames);
		}
		return !g_framesOnScreen || g_framesOnScreen() > shownBefore;
	}
} // namespace

void TestChip(const std::string& resultPath)
{
	Result result(resultPath);
	result.Trying("device");
	IDirect3D9* const direct3D = d3d9::OpenDirect3D();
	IDirect3DDevice9* const device = direct3D ? MakeDevice(direct3D) : nullptr;
	if (!device)
	{
		Log("the chip test: no device");
		return; // (the game can't draw either, and tells why)
	}
	d3d9::ChooseDxtStorage(direct3D);
	chip::Painter small(device, chip::kSmall), large(device, chip::kLarge);
	const bool isMade = small.MakeAll() && large.MakeAll();
	result.Add("device", isMade ? 0 : -1);
	for (int round = 0; round < kRounds && isMade; ++round)
	{
		for (const chip::Probe& probe : chip::Probes())
		{
			if (probe.hasMarks && d3d9::HangsOnMarks())
			{
				continue;
			}
			result.Trying(probe.name);
			if (probe.hasMarks && IsHangAsked())
			{
				pause();
			}
			device->BeginScene();
			const int wrong = probe.paint(round % 2 ? large : small);
			device->EndScene();
			result.Add(probe.name, wrong);
		}
		usleep(kBetweenRounds);
	}
	for (const auto& [name, wrong] : result.Wrong())
	{
		Log("the chip test: %s %s (%d)", name.c_str(), wrong ? "WRONG" : "ok", wrong);
	}
	if (g_window && isMade)
	{
		result.Trying("screen");
		const bool isShown = ShowPicture(small);
		Log("the chip test: the picture is %s", isShown ? "shown" : "NOT SHOWN");
		if (isShown)
		{
			result.Shown();
			sleep(kLongestLook);
			return;
		}
		result.Add("screen", -1);
	}
	result.Done();
}
