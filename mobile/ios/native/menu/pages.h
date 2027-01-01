// The start screen: which of its pages is shown, the line at the bottom, and the question over it. menu_view.mm puts
// all of it on the screen.
#pragma once
#include "button_page.h"
#include "copying_page.h"
#include "credits_page.h"
#include "files_page.h"
#include "home_page.h"
#include "mod_page.h"
#include "mods_page.h"
#include "pad_page.h"
#include "settings_page.h"
#include "test_page.h"

namespace menu
{
	class Pages
	{
		Kit m_kit; // (first, as the pages are made with it)

	public:
		Pages(const Parts& parts, Options& options, const Layout& layout, Host host, std::function<void(const char*)> makeSound);
		Pages(const Pages&) = delete;

		Page Current() const { return m_page; }

		void Show(Page page);
		// down: how far the list of mods is scrolled now, for when the player comes back.
		void ShowMod(const mods::ModPointer& mod, float down);
		void ShowOnline(); // the settings for racing together

		bool IsAtOnline() const { return m_page == Page::kSettings && m_settings.ShowsOnline(); }

		// Where that leads: false when this is the main page, with nothing asked.
		bool GoBack();

		// Of the page, and of its list, which scrolls and is drawn from its own top left. Both tell anew what can be
		// pressed.
		void Draw(Canvas& canvas);
		void DrawList(Canvas& canvas);
		Items items, listItems;

		bool HasList() const { return Shown().ListHeight() > 0; }

		Box ListArea() const { return Shown().ListArea(); }

		float ListHeight() const { return Shown().ListHeight(); }

		// Goes up when another list is shown, which has to begin at its start.
		int ListNumber() const { return m_listNumber; }

		float ListStart() const { return Shown().ListStart(); }

		Box ListBar() const { return Shown().ListBar(); }

		bool IsListInPieces() const { return Shown().IsInPieces(); }

		std::string LookOf(const Box& part) const { return Shown().LookOf(part); }

		// Whether the page has all of the screen, without the line at the bottom.
		bool HasWholeScreen() const { return m_page == Page::kButtons || (m_page == Page::kMod && mod.HasWholeScreen()); }

		// Presses an item, which can be gone afterwards; with a step (-1 or 1) for a setting.
		void Press(bool isInList, int number, int step);

		// ---- questions: they take all presses
		void Ask(const Question& question);

		bool IsAsking() const { return !m_question.buttons.empty(); }

		// The number of the last one; Close takes it away when it is still there, and tells whether it was.
		int QuestionNumber() const { return m_questionNumber; }

		bool Close(int number);
		void DrawAsked(Canvas& canvas);

		bool IsTyping() const { return m_question.typed != nullptr; }

		// Of the question's buttons, among the question's items: before them is what the player types.
		int ItemOfButton(int button) const { return button + IsTyping(); }

		Items questionItems;

		Files& GameFiles() { return m_kit.host.files; }

		Status& Now() { return m_kit.host.status; }

		// Only the files can be shown then, as the game's own pictures aren't there yet.
		bool IsPlain() const { return m_kit.parts.isPlain; }

		bool IsCopying() const { return !m_kit.host.status.copying.empty(); }

		const Letters& TextLetters() const { return m_kit.parts.din; }

		Pad PadNow() const { return m_kit.host.pad(); }

		int MainItem() const { return Shown().MainItem(); }

		bool BeginsInList() const { return Shown().BeginsInList(); }

		SlotMachine slotMachine; // (first, as the page has it)
		CopyingPage copying;
		HomePage home;
		CreditsPage credits;
		ButtonPage buttons;
		PadPage pads;
		ModsPage mods;
		ModPage mod;

	private:
		PageView& Shown();

		const PageView& Shown() const { return const_cast<Pages*>(this)->Shown(); }

		void DrawBottom(Canvas& canvas);

		SettingsPage m_settings;
		TestPage m_test;
		FilesPage m_files;
		Page m_page;
		int m_listNumber = 0;
		std::string m_keptHelp;
		Question m_question;
		int m_questionNumber = 0;
	};
} // namespace menu
