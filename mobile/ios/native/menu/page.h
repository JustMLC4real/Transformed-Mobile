// What every page of the start screen is made with: where things are, what can be pressed, and what is asked of the
// app.
#pragma once
#include "mods/mods.h"
#include "options.h"
#include <functional>

namespace menu
{
	// Everything is in units of a 720th of the screen's height; on a screen narrower than 16 : 9, such as an iPad's, of
	// a 1280th of its width, with what is left above and below.
	struct Layout
	{
		// width, height: of the screen; first, second: what is taken on either side of it, by the camera or a round
		// corner.
		Layout(float width, float height, float first, float second);

		float unit;        // of the screen's own measure
		Box screen;        // its top is below 0 when there is something left above
		float left, right; // between these the pages have their things
	};

	enum class Page
	{
		kHome,
		kSettings,
		kButtons,
		kPads,
		kTest,
		kMods,
		kMod,
		kFiles,
		kCredits
	};

	struct Item
	{
		Box area;
		std::string help;                     // for the line at the bottom
		std::function<void()> press;          // nothing for a setting
		bool isSilent = false;                // (it makes its own sound)
		bool isChoice = false;                // one of a few, of which one is always chosen
		std::function<void(int)> step;        // of a setting: one value back (-1) or further (1)
		float lowerUntil = 0, higherFrom = 0; // where its arrows are
		std::function<void(float)> slide;     // of a slider: to a part (0 to 1) of it
		std::function<void()> slid;           // when the finger lets go of it
		float slideFrom = 0, slideTo = 0;
		bool isInPanel = false; // of a page, which a controller enters with a press and leaves by going back
		bool isForFingers = false; // a controller has another way to do it, and passes it by
	};

	// What can be pressed on a page. It is told anew with every picture.
	struct Items
	{
		std::vector<Item> all;
		int pressed = -1; // the one that a finger is on
		int aimed = -1;   // the one that a controller is at
		bool usesPad = false; // the player uses one, which can also be at an item of the page's other part

		Item& Add(const Box& area, const std::string& help, std::function<void()> press);

		// For the one that is added next.
		bool IsNextDown() const { return int(all.size()) == pressed; }

		bool IsNextAimed() const { return int(all.size()) == aimed; }
	};

	// A question to the player over the page, or something to tell. The last button is also what going back means;
	// those without an action only close it.
	struct Question
	{
		std::string title, text;
		std::vector<std::string> buttons;
		std::vector<std::function<void()>> actions;
		// When the player is to type something: what it is so far, and what a press on it does, as the keyboard may be gone.
		std::function<std::string()> typed = nullptr;
		std::function<void()> typeOn = nullptr;
	};

	// The controller that was used last.
	struct Pad
	{
		bool isThere = false;
		std::string name, key; // key: the same for each one of this kind
		bool isSony = false;
		bool canShake = false;
		uint32_t pressed = 0; // a bit for each button of PadChoice

		std::string NameOfPress() const; // of the button that presses something on the start screen
	};

	// The player's own copies of the game: what is there, and what was chosen and still has to be taken (files/game_files.h).
	struct Files
	{
		bool isReady = false; // the game can start
		bool hasPc = false, hasIos = false;
		bool isPcChosen = false, isIosChosen = false;
		bool canCopy = false, deletesCopies = false;
		bool lacksTouch = false; // the buttons can't be made of this iOS version
		std::function<bool(int)> hasSpeech; // in a language, by the game's number of it
	};

	// What goes on behind the start screen.
	struct Status
	{
		std::string copying; // a file, and after three spaces how far it is; nothing when nothing is copied
		float copied = 0;    // how far all of it is, from 0 to 1
		std::string looking; // what to say while the app looks at what the player chose
		std::string problem; // what went wrong
		bool hasUpdate = false; // there is a newer version of the app
	};

	// What the pages can't do themselves.
	struct Host
	{
		std::string version;
		std::string credits; // the text of android/assets/credits.txt

		std::function<void()> play, saveLog, lookForUpdate, offerTest, exportSave, importSave, chooseFile, chooseFolder, copyFiles,
			makeShortcut, searchMods, deleteSave;
		// For racing together with others.
		std::function<void()> chooseName, joinFriend;
		std::function<void()> choseWay; // by Wi-Fi, the internet or not at all
		std::function<void(bool)> setDeletesCopies;
		std::function<void(const Question&)> ask;
		std::function<void(Page)> show;

		std::shared_ptr<mods::Mods> mods;
		std::function<void(const mods::Mod&)> tellRival; // when another mod that is on has the same files as this one
		std::function<void(const std::string&)> openPage; // in the player's browser
		std::function<void(const mods::ModPointer&)> showMod;

		std::function<Pad()> pad;
		std::function<void(int)> tryPadShake, tryDeviceShake; // as strong as this percentage
		// The folder with the pictures of the touch buttons, when they are ready; or nothing when they can't be made.
		std::function<void(bool isWindows, std::function<void(const std::string&)>)> buttonPictures;
		Files files;
		Status status;
	};

	struct Kit
	{
		const Parts& parts;
		Options& options;
		const Layout layout;
		Host host;
	};

	class PageView
	{
	public:
		explicit PageView(Kit& kit) : m_kit(kit), m_parts(kit.parts), m_options(kit.options), m_layout(kit.layout) {}

		virtual ~PageView() = default;

		// When the page is shown.
		virtual void Open() {}

		virtual void Draw(Canvas& canvas, Items& items) = 0;

		// Of a page with a list that scrolls: it is drawn from its own top left.
		virtual Box ListArea() const { return {}; }

		virtual float ListHeight() const { return 0; }

		virtual void DrawList(Canvas&, Items&) {}

		// How far down it is at first.
		virtual float ListStart() const { return 0; }

		// Where its scroll bar is, which is as wide as its picture.
		virtual Box ListBar() const
		{
			const Box list = ListArea();
			return {list.right - 32, list.top + 2, list.right, list.bottom};
		}

		// A long list is drawn a piece at a time, as the player gets there. Then it tells what there is to see in a part of it: as long
		// as that stays the same, the piece doesn't have to be drawn anew.
		virtual bool IsInPieces() const { return false; }

		virtual std::string LookOf(const Box&) const { return ""; }

		// The item whose help is shown when nothing is pressed, and that a controller begins at.
		virtual int MainItem() const { return 0; }

		// Which one of its lists it shows: another one has to begin at its start.
		virtual int ListShown() const { return 0; }

		virtual bool BeginsInList() const { return false; } // then it is the first one there

		// Going back within the page; false: there is nothing to go back from.
		virtual bool GoBack() { return false; }

	protected:
		// A button with a text on it; lit: as what is chosen.
		void AddButton(Canvas& canvas, Items& items, const Box& area, const std::string& text, const std::string& help,
			std::function<void()> press, bool isLit = false, float high = 17) const;
		// As high as this, or as fits the longest of them in so much room: for buttons that are to have letters alike.
		float HeightOfTexts(const std::vector<std::string>& texts, float high, float room) const;
		// A name, and in a bar beside it a value.
		void AddChoice(Canvas& canvas, Items& items, const Box& area, const std::string& name, const std::string& value,
			float valueWidth, const std::string& help, std::function<void()> press) const;

		Kit& m_kit;
		const Parts& m_parts;
		Options& m_options;
		const Layout& m_layout;
	};

	// The rows of a list.
	constexpr float kRowHeight = 48, kRowStep = 56, kListEnd = 12;
	constexpr float kScrollBar = 40; // what it takes beside the list
	constexpr float kPageTop = 122, kPageBottom = 624;
} // namespace menu
