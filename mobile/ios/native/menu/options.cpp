#include "options.h"
#include "device_test.h"
#include "words.h"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <fstream>

namespace menu
{
	namespace
	{
		constexpr int kUsualLevel = 1; // Low
		const char* const kLevelKeys[kLevels] = {"verylow", "low", "medium", "high", "ultra"};
		// In the order of the game's own setting.
		const std::vector<std::string> kGameLanguages = {"en", "fr", "de", "it", "es"};
		const std::vector<std::string> kMenuLanguages(kLanguageCodes, kLanguageCodes + kLanguages);

		constexpr int kMotionBlur = 12; // its place in the list
		// Of the game's levels, 0 to 4, the one that blurs as far as the original.
		constexpr int kFullBlur = 3;

		// What is chosen while a race is loaded; the test has these of the lowest level all the time.
		const std::vector<std::string> kLoaded = {"SART_TEXTURELEVEL", "SART_TEXTUREFILTER", "SART_MODELLEVEL"};

		// Milliseconds more than at the High level, as shares of the frame they were measured with.
		std::vector<double> Milliseconds(std::vector<double> costs)
		{
			constexpr double kFrame = 19.16;
			for (double& cost : costs)
			{
				cost /= kFrame;
			}
			return costs;
		}

		const std::vector<int> kResolutions = {25, 35, 50, 60, 70, 75, 85, 100};

		// Every level as it comes: a value for each setting, in the order of the list.
		const int kUsual[kLevels][13] = {
			// resolution, frames, shadows, edges, light, occlusion, FXAA, filter, textures, models, water, reflections,
			// blur
			{35, 60, -1, 1, 0, 0, 0, 0, 1, -1, 0, 0, 0},
			{60, 60, 2, 1, 1, 0, 1, 2, 2, 0, 2, 0, 0},
			{75, 60, 2, 1, 1, 1, 1, 2, 2, 1, 2, 0, 0},
			{100, 60, 2, 1, 1, 1, 1, 2, 2, 1, 2, 0, 0},
			{100, 60, 3, 2, 1, 2, 1, 4, 2, 2, 3, 1, 0},
		};

		const std::vector<std::string>& CodesOf(bool isOfGame)
		{
			return isOfGame ? kGameLanguages : kMenuLanguages;
		}

		const char* LanguageKey(bool isOfGame)
		{
			return isOfGame ? "gamelanguage" : "launcherlanguage";
		}

		int PlaceIn(const std::vector<std::string>& codes, const std::string& code)
		{
			const auto found = std::find(codes.begin(), codes.end(), code);
			return found == codes.end() ? -1 : int(found - codes.begin());
		}

		// The same rounding as the game's (SeWindow_Tasks_Create.cpp, PhoneSceneScale).
		std::string PartOf(int size, int percent)
		{
			return std::to_string(int(std::floor(float(size * percent) / 400 + .5f)) * 4);
		}
	} // namespace

	Options::Options(const std::string& folder, const Device& device)
		: online(folder, device.server), m_folder(folder), m_file(folder + "/settings.txt"), m_device(device)
	{
		std::ifstream kept(m_file);
		std::string key;
		for (int value = 0; kept >> key >> value;)
		{
			m_kept[key] = value;
		}
		m_level = std::clamp(Kept("level", kUsualLevel), 0, kLevels - 1);
		ChooseWords();
	}

	// ---- keeping

	int Options::Kept(const std::string& key, int otherwise) const
	{
		const auto found = m_kept.find(key);
		return found == m_kept.end() ? otherwise : found->second;
	}

	void Options::Keep(const std::string& key, int value)
	{
		m_kept[key] = value;
		Save();
	}

	void Options::Forget(const std::string& key)
	{
		m_kept.erase(key);
		Save();
	}

	// Beside the old file first: so there is never half a file.
	void Options::Save() const
	{
		const std::string fresh = m_file + ".new";
		std::ofstream file(fresh);
		for (const auto& [key, value] : m_kept)
		{
			file << key << ' ' << value << '\n';
		}
		file.close();
		if (file)
		{
			rename(fresh.c_str(), m_file.c_str());
		}
	}

	// ---- the levels

	void Options::ChooseLevel(int level)
	{
		m_level = level;
		Keep("level", level);
	}

	std::string Options::NameOf(int level)
	{
		static const char* const kNames[] = {"VERY LOW", "LOW", "MEDIUM", "HIGH", "ULTRA"};
		return Say(kNames[level]);
	}

	std::string Options::About(int level)
	{
		static const char* const kTexts[] = {
			"The fastest one: a coarse picture, the cars without shadows. For devices on which Low is too slow",
			"For lighter devices, or to play as long as possible on one charge",
			"Stays smooth, even when the device gets hot", "Native resolution, with the PC version's graphics",
			"Everything at its best. Only for the fastest devices"};
		return Say(kTexts[level]);
	}

	std::vector<Setting> Options::Settings() const
	{
		std::vector<std::string> sizes;
		for (const int percent : kResolutions)
		{
			sizes.push_back(
				percent == 100
					? Say("Native %s", {std::to_string(m_device.width) + "x" + std::to_string(m_device.height)})
					: std::to_string(percent) + "%  " + PartOf(m_device.width, percent) + "x" +
						  PartOf(m_device.height, percent));
		}
		const std::vector<int> rates = FrameRates();
		std::vector<std::string> rateNames;
		for (const int rate : rates)
		{
			rateNames.push_back(std::to_string(rate));
		}
		const std::vector<std::string> offOn = {Say("Off"), Say("On")};
		return {
			{"scene", "SASRT_SCENE", Say("Resolution"),
				Say("How sharp the 3D world is. Buttons and texts always stay at full resolution."), kResolutions,
				sizes, {}},
			{"rate", "SART_FRAMECAP", Say("Frames a second"),
				Say("30 is steadier on a slow device and saves battery. More than 60 is smoother, but takes far more "
					"of it."),
				rates, rateNames, {}},
			{"shadow", "SART_SHADOWLEVEL", Say("Shadows"),
				Say("How sharp the shadows are drawn. Track only: none of the cars."), {-1, 0, 1, 2, 3},
				{Say("Track only"), Say("Low"), Say("Medium"), Say("High"), Say("Very high")},
				Milliseconds({-1.7, -.2, -.15, 0, .7})},
			{"edges", "SART_SHADOWQUALITY", Say("Shadow edges"), Say("How smooth the edges of shadows are."), {1, 2},
				{Say("Normal"), Say("Extra soft")}, Milliseconds({0, .2})},
			{"light", "SART_LIGHTLEVEL", Say("Lighting"),
				Say("Simple leaves out the shine that the light gives the road and the cars."), {0, 1},
				{Say("Simple"), Say("Full")}, {}},
			{"occlusion", "SART_AMBIENTOCCLUSION", Say("Ambient occlusion"),
				Say("Soft shade in corners and under cars. Fine and Finest cost a lot."), {0, 1, 2, 3},
				{Say("Off"), Say("Normal"), Say("Fine"), Say("Finest")}, Milliseconds({-1.9, 0, 6.9, 21.6})},
			{"antialias", "SART_ANTIALIAS", Say("Smooth edges"), Say("Takes the steps off edges (FXAA)."), {0, 1},
				offOn, {}},
			{"filter", "SART_TEXTUREFILTER", Say("Texture filter"), Say("Keeps the road sharp in the distance."),
				{0, 1, 2, 3, 4}, {Say("Off"), "2x", "4x", "8x", "16x"}, Milliseconds({-.3, -.2, 0, .4, .9})},
			{"texture", "SART_TEXTURELEVEL", Say("Textures"), Say("Lower saves memory, but makes everything blurrier."),
				{0, 1, 2}, {Say("Low"), Say("Medium"), Say("Full")}, {}},
			{"model", "SART_MODELLEVEL", Say("Detailed cars"), Say("How many cars get their detailed model."),
				{-1, 0, 1, 2}, {Say("None"), Say("Few"), Say("Normal"), Say("All")}, Milliseconds({-1, -1, 0, 0})},
			{"water", "SART_WATERLEVEL", Say("Water"), Say("How fine the waves are."), {0, 1, 2, 3},
				{Say("Low"), Say("Medium"), Say("High"), Say("Very high")}, {}},
			{"reflections", "SART_REFLECTIONS", Say("Water reflections"),
				Say("The scenery and the cars show in the water."), {0, 1}, offOn, Milliseconds({0, .75})},
			{"blur", "SART_MOTIONBLUR", Say("Motion blur"), Say("Blurs the picture at high speed."),
				{0, kFullBlur}, offOn, {}},
		};
	}

	// 30, 60, the fastest of the screen, and the usual ones that go evenly into that.
	std::vector<int> Options::FrameRates() const
	{
		std::vector<int> rates = {30, 60};
		for (const int rate : {90, 120, 144})
		{
			if (rate < m_device.fastestScreen && m_device.fastestScreen % rate == 0)
			{
				rates.push_back(rate);
			}
		}
		if (m_device.fastestScreen > rates.back())
		{
			rates.push_back(m_device.fastestScreen);
		}
		return rates;
	}

	std::string Options::KeyOf(int level, int setting) const
	{
		return std::string(kLevelKeys[level]) + "." + Settings()[size_t(setting)].key;
	}

	int Options::ValueOf(int level, int setting) const
	{
		const int value = Kept(KeyOf(level, setting), kUsual[level][setting]);
		// (it was kept as 1 before the game had more levels of it)
		return setting == kMotionBlur && value != 0 ? kFullBlur : value;
	}

	int Options::IndexOf(int level, int setting) const
	{
		const std::vector<int> values = Settings()[size_t(setting)].values;
		const auto found = std::find(values.begin(), values.end(), ValueOf(level, setting));
		return found == values.end() ? 0 : int(found - values.begin());
	}

	std::string Options::LabelOf(int level, int setting) const
	{
		return Settings()[size_t(setting)].labels[size_t(IndexOf(level, setting))];
	}

	bool Options::IsChanged(int level, int setting) const
	{
		return ValueOf(level, setting) != kUsual[level][setting];
	}

	bool Options::IsChanged(int level) const
	{
		for (int setting = 0; setting < int(std::size(kUsual[0])); ++setting)
		{
			if (IsChanged(level, setting))
			{
				return true;
			}
		}
		return false;
	}

	bool Options::Step(int setting, int way)
	{
		const std::vector<int> values = Settings()[size_t(setting)].values;
		const int index = IndexOf(m_level, setting) + way;
		if (index < 0 || index >= int(values.size()))
		{
			return false;
		}
		const int value = values[size_t(index)];
		value == kUsual[m_level][setting] ? Forget(KeyOf(m_level, setting)) : Keep(KeyOf(m_level, setting), value);
		return true;
	}

	void Options::Restore(int level)
	{
		for (int setting = 0; setting < int(std::size(kUsual[0])); ++setting)
		{
			m_kept.erase(KeyOf(level, setting));
		}
		Save();
	}

	std::vector<int> Options::ValuesOf(int level) const
	{
		std::vector<int> values;
		for (int setting = 0; setting < int(std::size(kUsual[0])); ++setting)
		{
			values.push_back(ValueOf(level, setting));
		}
		return values;
	}

	// ---- languages: 0 is the device's own, and the others follow

	bool Options::HasDeviceLanguage(bool isOfGame) const
	{
		return PlaceIn(CodesOf(isOfGame), m_device.language) >= 0;
	}

	int Options::LanguageOf(bool isOfGame) const
	{
		const int chosen = std::clamp(Kept(LanguageKey(isOfGame), 0), 0, int(CodesOf(isOfGame).size()));
		return chosen ? chosen - 1 : std::max(PlaceIn(CodesOf(isOfGame), m_device.language), 0);
	}

	std::string Options::NameOfGameLanguage() const
	{
		return NameOfLanguage(PlaceIn(kMenuLanguages, kGameLanguages[size_t(GameLanguage())]));
	}

	std::string Options::LanguageLabel(bool isOfGame) const
	{
		const std::string name =
			NameOfLanguage(PlaceIn(kMenuLanguages, CodesOf(isOfGame)[size_t(LanguageOf(isOfGame))]));
		if (Kept(LanguageKey(isOfGame), 0))
		{
			return name;
		}
		return Say(HasDeviceLanguage(isOfGame) ? "Device (%s)" : "Automatic (%s)", {name});
	}

	bool Options::CanStepLanguage(bool isOfGame, int way) const
	{
		const int wanted = Kept(LanguageKey(isOfGame), 0) + way;
		return wanted >= 0 && wanted <= int(CodesOf(isOfGame).size());
	}

	bool Options::StepLanguage(bool isOfGame, int way)
	{
		if (!CanStepLanguage(isOfGame, way))
		{
			return false;
		}
		Keep(LanguageKey(isOfGame), Kept(LanguageKey(isOfGame), 0) + way);
		ChooseWords();
		return true;
	}

	void Options::ChooseWords() const
	{
		ChooseLanguage(LanguageOf(false));
	}

	// ---- the colour of the Dreamcast's logo

	static const char* const kLogoColours[] = {"", "Blue", "Orange"};
	// A country that has it, for the game's own table of countries (SumoPlatformSupport.cpp).
	static const char* const kCountries[] = {"", "GB", "JP"};

	int Options::LogoColour() const
	{
		return std::clamp(Kept("region", 0), 0, int(std::size(kLogoColours)) - 1);
	}

	std::string Options::LogoColourLabel() const
	{
		const int choice = LogoColour();
		return choice					   ? Say(kLogoColours[choice])
			   : m_device.country.empty() ? Say("Automatic")
										   : Say("Automatic (%s)", {m_device.country});
	}

	bool Options::CanStepLogoColour(int way) const
	{
		const int wanted = LogoColour() + way;
		return wanted >= 0 && wanted < int(std::size(kLogoColours));
	}

	bool Options::StepLogoColour(int way)
	{
		if (!CanStepLogoColour(way))
		{
			return false;
		}
		Keep("region", LogoColour() + way);
		return true;
	}

	std::string Options::Country() const
	{
		const int choice = LogoColour();
		return choice ? kCountries[choice] : m_device.country;
	}

	// ---- the touch controls. Without an iOS version there are only those of Windows

	Controls Options::GetControls() const
	{
		return m_device.hasTouchScreens ? Controls(std::clamp(Kept("controls", 0), 0, 2)) : Controls::kWindows;
	}

	std::string Options::ControlsLabel() const
	{
		switch (GetControls())
		{
		case Controls::kMobile:
			return "Android/iOS";
		case Controls::kWindows:
			return "Windows";
		case Controls::kTilt:
			return Say("Tilt");
		}
	}

	bool Options::CanStepControls(int way) const
	{
		const int wanted = int(GetControls()) + way;
		return m_device.hasTouchScreens && wanted >= 0 && wanted <= int(Controls::kTilt);
	}

	bool Options::StepControls(int way)
	{
		if (!CanStepControls(way))
		{
			return false;
		}
		Keep("controls", int(GetControls()) + way);
		return true;
	}

	ButtonPlaces Options::Places() const
	{
		return ButtonPlaces(m_folder, GetControls() == Controls::kWindows, GetControls() == Controls::kTilt);
	}

	// ---- shaking

	static const char* const kTouchShakes[] = {"Off", "Weak", "Normal", "Strong"}; // each 50% more
	static constexpr int kNormalShake = 2;

	int Options::TouchShake() const
	{
		return CanShake() ? 50 * std::clamp(Kept("touchshake", kNormalShake), 0, int(std::size(kTouchShakes)) - 1) : 0;
	}

	std::string Options::TouchShakeLabel() const
	{
		return Say(kTouchShakes[TouchShake() / 50]);
	}

	bool Options::CanStepTouchShake(int way) const
	{
		const int wanted = TouchShake() / 50 + way;
		return CanShake() && wanted >= 0 && wanted < int(std::size(kTouchShakes));
	}

	bool Options::StepTouchShake(int way)
	{
		if (!CanStepTouchShake(way))
		{
			return false;
		}
		Keep("touchshake", TouchShake() / 50 + way);
		return true;
	}

	void Options::SetQuickStart(bool isOn)
	{
		Keep("quickstart", isOn);
	}

	// ---- numbers over the game

	static const char* const kReadouts[] = {"Off", "FPS", "FPS, memory", "FPS, memory, heat"};

	std::string Options::ReadoutLabel() const
	{
		const int count = std::clamp(Kept("readout", 0), 0, int(std::size(kReadouts)) - 1);
		return Say(kReadouts[count]);
	}

	bool Options::CanStepReadout(int way) const
	{
		const int wanted = Kept("readout", 0) + way;
		return wanted >= 0 && wanted < int(std::size(kReadouts));
	}

	bool Options::StepReadout(int way)
	{
		if (!CanStepReadout(way))
		{
			return false;
		}
		Keep("readout", Kept("readout", 0) + way);
		return true;
	}

	void Options::SetAllUnlocked(bool isOn)
	{
		Keep("unlockall", isOn);
	}

	// ---- for the game

	std::string Options::Environment() const
	{
		std::string text;
		const std::vector<Setting> settings = Settings();
		for (size_t i = 0; i < settings.size(); ++i)
		{
			text += settings[i].variable + "=" + std::to_string(ValueOf(m_level, int(i))) + " ";
		}
		text += GetControls() == Controls::kWindows ? "SART_TOUCHMODE=windows " : "SART_TOUCHMODE=mobile ";
		text += GetControls() == Controls::kTilt ? "SART_TILT=1 " : "SART_TILT=0 ";
		text += Places().Environment();
		text += TouchShake() ? "SASRT_SHAKEDEVICE=" + std::to_string(TouchShake()) + " " : "";
		text += PadShake() != 100 ? "SASRT_SHAKE=" + std::to_string(PadShake()) + " " : "";
		text += HasHornetShake() ? "SART_HORNETSHAKE=1 " : "";
		text += HasQuickStart() ? "SART_SKIPINTRO=1 " : "";
		text += HasAllUnlocked() ? "SART_UNLOCKALL=1 " : "";
		text += UsesJustVk() ? "SASRT_RENDERER=justvk " : "";
		text += Country().empty() ? "" : "SASRT_COUNTRY=" + Country() + " ";
		text += online.Environment();
		text += Kept("readout", 0) ? "SASRT_SHOWFPS=" + std::to_string(Kept("readout", 0)) + " " : "";
		return text + "SART_LANGUAGE=" + std::to_string(LanguageOf(true));
	}

	// ---- the device's test

	int Options::LevelOfKey(const std::string& key)
	{
		return PlaceIn({kLevelKeys, kLevelKeys + kLevels}, key);
	}

	std::vector<int> Options::UsualValues(int level)
	{
		return {std::begin(kUsual[level]), std::end(kUsual[level])};
	}

	void Options::Optimize(const DeviceTest& test, int level)
	{
		const int resolution = test.BestResolution(*this, level);
		Restore(level);
		if (resolution != kUsual[level][kResolution])
		{
			Keep(KeyOf(level, kResolution), resolution);
		}
	}

	bool Options::IsOptimized(const DeviceTest& test, int level) const
	{
		std::vector<int> values = UsualValues(level);
		values[kResolution] = test.BestResolution(*this, level);
		return ValuesOf(level) == values;
	}

	std::vector<int> Options::ValuesInTest(int level)
	{
		std::vector<int> values = UsualValues(level);
		for (const int loaded : {7, 8, 9}) // (the filter, the textures and the cars: kLoaded)
		{
			values[size_t(loaded)] = kUsual[0][loaded];
		}
		return values;
	}

	// It starts at the lowest level, as that comes, and has all of them to go through.
	std::string Options::TestEnvironment() const
	{
		const std::vector<Setting> settings = Settings();
		std::string text, levels;
		for (size_t i = 0; i < settings.size(); ++i)
		{
			text += settings[i].variable + "=" + std::to_string(kUsual[0][i]) + " ";
		}
		for (int level = 0; level < kLevels; ++level)
		{
			levels += (level ? ";" : "") + std::string(kLevelKeys[level]);
			char before = ':';
			for (size_t i = 0; i < settings.size(); ++i)
			{
				if (i != kFrameRate && PlaceIn(kLoaded, settings[i].variable) < 0)
				{
					levels += before + settings[i].variable + "=" + std::to_string(kUsual[level][i]);
					before = ',';
				}
			}
		}
		std::string fastRates;
		for (const int rate : FrameRates())
		{
			fastRates += rate > 60 ? (fastRates.empty() ? " SASRT_TESTRATES=" : ",") + std::to_string(rate) : "";
		}
		// (the app has a bar of its own; and room for the finest waves is made once)
		return text + "SART_HIDEHUD=1 SART_WATERLEVEL=3 SART_TOUCHMODE=windows SART_LANGUAGE=" +
			   std::to_string(LanguageOf(true)) + " SASRT_TESTSTOP=" + std::to_string(DeviceTest::SlowestInTest()) +
			   fastRates + " SASRT_TESTLEVELS=" + levels;
	}
} // namespace menu
