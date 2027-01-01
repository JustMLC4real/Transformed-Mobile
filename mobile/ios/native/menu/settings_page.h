// The settings: on the left the levels, and the general settings that go for every level; on the right a list with the
// settings of the chosen one.
#pragma once
#include "page.h"

namespace menu
{
	// The general settings are in parts: few enough in each to see all at once.
	enum class GeneralPart
	{
		kGeneral,
		kControls,
		kGraphics,
		kOnline
	};

	class SettingsPage : public PageView
	{
	public:
		using PageView::PageView;

		void Open() override;
		void Draw(Canvas& canvas, Items& items) override;
		Box ListArea() const override;
		float ListHeight() const override;
		void DrawList(Canvas& canvas, Items& items) override;

		int MainItem() const override { return m_showsGeneral ? kLevels : m_options.Level(); }

		int ListShown() const override { return m_showsGeneral ? kLevels + int(m_part) : m_options.Level(); }

		void ShowGeneral(GeneralPart part)
		{
			m_showsGeneral = true;
			m_part = part;
		}

		bool ShowsOnline() const { return m_showsGeneral && m_part == GeneralPart::kOnline; }

		// The help of what was touched last, by which its row stays lit.
		std::string keptHelp;

	private:
		// What a row of the list shows.
		struct Row
		{
			std::string name, help, label;
			bool canGoLower = false, canGoHigher = false, isChanged = false;
			std::function<void(int)> step;
			std::function<void()> open; // instead of values
		};

		void DrawChoice(Canvas& canvas, Items& items, int number, const std::string& help);
		void DrawLevel(Canvas& canvas, Items& items, int level);
		void DrawGeneral(Canvas& canvas, Items& items);
		void DrawPanel(Canvas& canvas, Items& items);
		void DrawParts(Canvas& canvas, Items& items);
		void DrawResets(Canvas& canvas, Items& items);
		void AddReset(Canvas& canvas, Items& items, float left, float right, const std::string& text,
			const std::string& help, bool isSo, std::function<void()> press) const;
		std::vector<Row> Rows() const;
		std::vector<Row> GeneralRows() const;
		std::vector<Row> ControlsRows() const;
		std::vector<Row> GraphicsRows() const;
		std::vector<Row> OnlineRows() const;
		Row LanguageRow(
			bool isOfGame, const std::string& name, const std::string& help, const std::string& helpWithout) const;
		Row SwitchRow(const std::string& name, const std::string& help, bool isOn, void (Options::*set)(bool)) const;
		void DrawRow(Canvas& canvas, Items& items, const Row& row, const Box& area) const;
		float PanelLeft() const;

		bool m_showsGeneral = false;
		GeneralPart m_part = GeneralPart::kGeneral;
	};
} // namespace menu
