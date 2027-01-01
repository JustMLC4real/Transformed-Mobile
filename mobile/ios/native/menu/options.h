// What the player can set: five levels of the picture, each with changes of the player's own, the languages, the touch
// controls and the quick start. Kept in a file in the app's folder. The Android app has the same in SettingList.java
// and Options.java, with more that iOS has no use for, or not yet.
#pragma once
#include "button_places.h"
#include "online.h"
#include "parts.h"

namespace menu
{
	class DeviceTest;

	struct Setting
	{
		std::string key, variable, name, help;
		std::vector<int> values;
		std::vector<std::string> labels;
		std::vector<double> costs; // of each value, as the share of a frame's time on the video chip at the High level
	};

	// The places of some of them in the list.
	enum SettingPlace
	{
		kResolution,
		kFrameRate,
		kCars = 9
	};

	enum class Controls
	{
		kMobile, // the buttons, race screen and pause menu of the iOS version
		kWindows,
		kTilt // steering by tilting the device, with those of the iOS version
	};

	// What the app knows of the device.
	struct Device
	{
		int width, height;    // pixels
		std::string language; // its code, such as nl
		bool hasTouchScreens; // those of the iOS version were made (files/made_art.h)
		bool canShake;
		int fastestScreen;    // the most frames a second that it can show
		std::string country;  // where the player lives, by iOS's settings: two letters, or nothing
		std::string server;   // for racing together over the internet; it isn't the device's, but the builder's
	};

	class Options
	{
	public:
		// folder: where all of it is kept.
		Options(const std::string& folder, const Device& device);

		const std::string& Folder() const { return m_folder; }

		Online online; // racing together with others

		// ---- the levels

		int Level() const { return m_level; }

		void ChooseLevel(int level);
		static std::string NameOf(int level);
		static std::string About(int level);

		// (in the language of now)
		std::vector<Setting> Settings() const;
		std::vector<int> FrameRates() const; // that the screen can show
		int IndexOf(int level, int setting) const; // which of the setting's values it has
		std::string LabelOf(int level, int setting) const;
		bool IsChanged(int level, int setting) const;
		bool IsChanged(int level) const;
		// One value further or back in the chosen level. False at the end.
		bool Step(int setting, int way);
		void Restore(int level); // as it comes
		std::vector<int> ValuesOf(int level) const;

		// ---- what goes for every level. The steps are false at the end.

		// The device's own language, or one that was chosen.
		std::string LanguageLabel(bool isOfGame) const;
		bool CanStepLanguage(bool isOfGame, int way) const;
		bool StepLanguage(bool isOfGame, int way);
		bool HasDeviceLanguage(bool isOfGame) const;

		// The Dreamcast's logo on AGES' boat has the colour that it had where the player lives, or one that was chosen. The PC
		// version asks Windows for the country.
		std::string LogoColourLabel() const;
		bool CanStepLogoColour(int way) const;
		bool StepLogoColour(int way);

		Controls GetControls() const;
		std::string ControlsLabel() const;
		bool CanStepControls(int way) const;
		bool StepControls(int way);

		int GameLanguage() const { return LanguageOf(true); } // the game's number of it

		std::string NameOfGameLanguage() const;

		bool HasTouchScreens() const { return m_device.hasTouchScreens; }

		void SetHasTouchScreens(bool has) { m_device.hasTouchScreens = has; }

		ButtonPlaces Places() const; // of the touch buttons, for the controls that are chosen

		// How strongly the device itself shakes when the player steers by touch, and how strongly a controller does: a
		// percentage of what the game asks for.
		bool CanShake() const { return m_device.canShake; }

		int TouchShake() const;
		std::string TouchShakeLabel() const;
		bool CanStepTouchShake(int way) const;
		bool StepTouchShake(int way);

		static constexpr int kShakeStep = 10, kMostShake = 200;

		int PadShake() const { return Kept("shake", 100); }

		void SetPadShake(int percent) { Keep("shake", percent); }

		// AGES's car rocks as the Hornet of Daytona USA (guest/src/HornetShake.cpp).
		bool HasHornetShake() const { return Kept("hornetshake", 0); }

		void SetHornetShake(bool isOn) { Keep("hornetshake", isOn); }

		bool HasQuickStart() const { return Kept("quickstart", 0); }

		void SetQuickStart(bool isOn);

		// Numbers over the game (readout.h): nothing, or with each step one more of them.
		std::string ReadoutLabel() const;
		bool CanStepReadout(int way) const;
		bool StepReadout(int way);

		// What makes Metal of the game's drawing: JustMTL, or JustVK by way of MoltenVK.
		bool UsesJustVk() const { return Kept("justvk", 0); }

		void SetUsesJustVk(bool uses) { Keep("justvk", uses); }

		// All characters, tracks and modes, on a save of its own (game_screen.mm).
		bool HasAllUnlocked() const { return Kept("unlockall", 0); }

		void SetAllUnlocked(bool isOn);

		// ---- for the game

		// All of it as the game takes it: NAME=value, with spaces between.
		std::string Environment() const;

		// ---- the device's test (device_test.h)

		static int LevelOfKey(const std::string& key); // as the test calls it; or -1
		// A level as it comes, but as the test draws it.
		static std::vector<int> ValuesInTest(int level);
		std::string TestEnvironment() const;
		// Puts the level back, with the sharpest resolution that by the test keeps up on this device.
		void Optimize(const DeviceTest& test, int level);
		bool IsOptimized(const DeviceTest& test, int level) const;
		static std::vector<int> UsualValues(int level);

		std::string TestResult() const { return m_folder + "/test_result.txt"; }

		bool WasTestOffered() const { return Kept("testoffered", 0); }

		void SetTestOffered() { Keep("testoffered", 1); }

	private:
		int Kept(const std::string& key, int otherwise) const;
		void Keep(const std::string& key, int value);
		void Forget(const std::string& key);
		void Save() const;
		std::string KeyOf(int level, int setting) const;
		int ValueOf(int level, int setting) const;
		int LanguageOf(bool isOfGame) const; // the number that it comes to
		int LogoColour() const; // which was chosen; 0: by the device's country
		std::string Country() const;
		void ChooseWords() const;

		const std::string m_folder, m_file;
		Device m_device;
		std::map<std::string, int> m_kept; // only what was changed
		int m_level;
	};
} // namespace menu
