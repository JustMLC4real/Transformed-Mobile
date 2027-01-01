#include "parts.h"
#include <algorithm>
#include <stdexcept>

namespace menu
{
	namespace
	{
		const char* const kPictures[] = {"back", "logo", "gear", "flag", "star", "medal0", "medal1", "medal2", "medal3",
			"tab", "tab_lit", "tab_gloss", "tab_frame", "ball", "ball_lit", "ball_shine", "back_ball", "back_arrow",
			"left", "right", "value", "value_gloss", "scroll", "scroll_pill", "bar", "bar_lit", "bar_gloss",
			"bar_frame", "box", "box_lit", "box_gloss", "box_frame", "edge_square", "edge_round", "edge_side",
			"edge_low", "fill_round", "stripes", "line", "line_lit", "knob", "mark", "mark_in", "ribbon", "card",
			"globe",
			"slot", "slot_title", "slot_bar", "slot_slit", "coin", "fruit1", "fruit2", "fruit3", "fruit4", "fruit5",
			"fruit6", "fruit7", "fruit8", "save_back", "save_ring", "save_star", "save_disk", "pad_front", "pad_top",
			"pad_a", "pad_b", "pad_x", "pad_y", "pad_start", "pad_back", "pad_lb",
			"pad_rb", "pad_lt", "pad_rt"};

		// The window's look, as measured in the game.
		constexpr Colour kWindow = 0x9900A8FF, kWindowEdge = 0x8500001E;
		constexpr float kStripesShown = 92 / 255.f;
		constexpr float kCorner = 36; // the size of the pictures of its corners and edges, and how large they are drawn
		constexpr float kTitleBottom = 46; // how far down the place for the title goes

		// From this height on what is chosen gets a line round it: the edge of the game's buttons is as wide as they are high.
		constexpr float kNoButton = 100;
		constexpr float kHighButton = 56;   // from this height on a button is made of the higher kind of picture
		// Of a tab: how high one is in its pictures; before its name; from there to the middle of its round picture; and on to its end,
		// in those pictures.
		constexpr float kTabPicturesHeight = 54, kBeforeTabName = 30, kBeforeTabPicture = 53, kAfterTabPicture = 56;
		constexpr float kButtonBorder = 13; // what the pictures of buttons have around them for the glowing edge

		Colour WithAlpha(float shown)
		{
			return Colour(shown * 255) << 24 | 0xFFFFFF;
		}
	} // namespace

	Parts::Parts() : isPlain(true), bold(true), din(false) {}

	Parts::Parts(const std::string& folder) : isPlain(false), bold(folder, "bold"), din(folder, "din")
	{
		for (const char* const name : kPictures)
		{
			m_pictures[name] = std::make_unique<Picture>(folder + "/" + name + ".png");
		}
		m_lowestMedal = Find("medal0").InDarkGrey();
	}

	// ---- pieces of pictures

	const Picture& Parts::Find(const std::string& name) const
	{
		return *m_pictures.at(name);
	}

	void Parts::Whole(Canvas& canvas, const std::string& name, const Box& to, float shown) const
	{
		const Picture& picture = Find(name);
		canvas.Draw(picture, picture.Whole(), to, WithAlpha(shown), true);
	}

	// As wide as is needed: its ends keep their shape, and what is between them is stretched. The ends are as wide as
	// told in the picture's own pixels, of which each becomes so many units (scale).
	void Parts::Stretch(Canvas& canvas, const std::string& name, float left, float top, float right, float scale,
		float leftEnd, float rightEnd, Colour colour) const
	{
		const Picture& picture = Find(name);
		const float width = picture.Width(), height = picture.Height(), bottom = top + height * scale;
		float middleLeft = left + leftEnd * scale, middleRight = right - rightEnd * scale;
		if (middleLeft > middleRight)
		{
			middleLeft = middleRight = left + (right - left) * leftEnd / (leftEnd + rightEnd);
		}
		canvas.Draw(picture, {0, 0, leftEnd, height}, {left, top, middleLeft, bottom}, colour);
		canvas.Draw(picture, {leftEnd, 0, width - rightEnd, height}, {middleLeft, top, middleRight, bottom}, colour);
		canvas.Draw(picture, {width - rightEnd, 0, width, height}, {middleRight, top, right, bottom}, colour);
	}

	void Parts::DrawPicture(Canvas& canvas, const std::string& name, float x, float y, float high, float shown) const
	{
		const Picture& picture = Find(name);
		const float halfWidth = high * picture.Width() / picture.Height() / 2;
		Whole(canvas, name, {x - halfWidth, y - high / 2, x + halfWidth, y + high / 2}, shown);
	}

	void Parts::DrawMedal(Canvas& canvas, int level, float x, float y, float high) const
	{
		if (level)
		{
			DrawPicture(canvas, "medal" + std::to_string(level - 1), x, y, high);
			return;
		}
		canvas.Draw(*m_lowestMedal, m_lowestMedal->Whole(), {x - high / 2, y - high / 2, x + high / 2, y + high / 2},
			kWhite, true);
	}

	void Parts::DrawBackground(Canvas& canvas, const Box& screen) const
	{
		if (isPlain)
		{
			canvas.FillGradient(screen, {0xFF0B2F8A, 0xFF1560C8, 0xFF061440});
			return;
		}
		DrawClearBackground(canvas, screen);
		canvas.FillGradient(screen, {0xCC061C5E, 0x66103F9A, 0xE6051038});
	}

	void Parts::DrawClearBackground(Canvas& canvas, const Box& screen) const
	{
		// the picture is meant to be 16 wide and 9 high, and covers the screen
		const float scale = std::max(screen.Width() / 16, screen.Height() / 9);
		const float x = screen.MiddleX(), y = screen.MiddleY();
		Whole(canvas, "back", {x - 8 * scale, y - 4.5f * scale, x + 8 * scale, y + 4.5f * scale});
	}

	void Parts::DrawHeading(
		Canvas& canvas, float left, const std::string& title, const std::string& about, float room) const
	{
		bold.DrawFitted(canvas, title, left + 6, 72, 34, room, Align::kFrom, kWhite);
		din.DrawFitted(canvas, about, left + 8, 100, 15.5f, room, Align::kFrom, kSoft);
	}

	// ---- buttons: a narrow kind ("bar"), and one for higher ones ("box")

	void Parts::DrawButtonPart(Canvas& canvas, const Box& button, const std::string& part) const
	{
		const bool isLow = button.Height() < kHighButton;
		const float scale = button.Height() / (isLow ? 32 : 70), end = isLow ? 40 : 44, border = kButtonBorder * scale;
		Stretch(canvas, (isLow ? "bar" : "box") + part, button.left - border, button.top - border,
			button.right + border, scale, end, end);
	}

	// Steel, or deep blue and lit in the middle when it is the one to press.
	void Parts::DrawPlainButton(Canvas& canvas, const Box& area, bool isLit, bool isDown) const
	{
		constexpr float kRound = 7;
		if (isLit)
		{
			canvas.FillGlow(area, kRound, isDown ? 0xFF5C7CF0 : 0xFF3A55C8, 0xFF070D38);
		}
		else
		{
			canvas.FillRoundGradient(
				area, kRound, {isDown ? 0xE66F86C4 : 0xD9566A9E, isDown ? 0xE64A62A6 : 0xD92B3D74, 0xE6141F4C}, {0, .3f, 1});
		}
		const Box shine = {area.left + 3, area.top + 2.5f, area.right - 3, area.top + area.Height() * .42f};
		canvas.FillRoundGradient(shine, 5, {0x66FFFFFF, 0x0AFFFFFF}, {0, 1});
		canvas.DrawRoundEdge(area, kRound, 1.6f, isLit ? 0xFF7FB4FF : 0x80A9C3EE);
	}

	void Parts::DrawPlainEdge(Canvas& canvas, const Box& area) const
	{
		constexpr float kRound = 10;
		const Box around = {area.left - 3, area.top - 3, area.right + 3, area.bottom + 3};
		for (int i = 4; i > 0; --i) // from wide and faint to narrow
		{
			canvas.DrawRoundEdge(around, kRound, 3 + float(i) * 3.4f, Colour(26 + (4 - i) * 14) << 24 | (kCyan & 0xFFFFFF));
		}
		canvas.DrawRoundEdge(around, kRound, 3, kCyan);
	}

	void Parts::DrawButton(Canvas& canvas, const Box& area, bool isLit, bool isDown) const
	{
		if (isPlain)
		{
			DrawPlainButton(canvas, area, isLit, isDown);
			return;
		}
		DrawButtonPart(canvas, area, isLit || isDown ? "_lit" : "");
		DrawButtonPart(canvas, area, "_gloss");
	}

	// Its picture is dark inside, which belongs behind the button: that is left out.
	void Parts::DrawEdge(Canvas& canvas, const Box& area) const
	{
		if (isPlain || area.Height() >= kNoButton)
		{
			DrawPlainEdge(canvas, area);
			return;
		}
		canvas.Save();
		canvas.ClipOut({area.left + 1.5f, area.top + 1.5f, area.right - 1.5f, area.bottom - 1.5f});
		DrawButtonPart(canvas, area, "_frame");
		canvas.Restore();
	}

	void Parts::DrawButtonWithText(
		Canvas& canvas, const Box& area, const std::string& text, float high, bool isLit) const
	{
		DrawButton(canvas, area, isLit);
		if (isLit)
		{
			DrawEdge(canvas, area);
		}
		bold.DrawFitted(
			canvas, text, area.MiddleX(), area.MiddleY() + high * .38f, high, area.Width() - 26, Align::kRound, kWhite);
	}

	// ---- round things

	void Parts::DrawBall(Canvas& canvas, float x, float y, float radius, bool isLit) const
	{
		DrawPicture(canvas, isLit ? "ball_lit" : "ball", x, y, radius * 2 / .927f);
	}

	void Parts::DrawGear(Canvas& canvas, float x, float y, float radius, bool isLit) const
	{
		DrawBall(canvas, x, y, radius, isLit);
		DrawPicture(canvas, "gear", x, y, radius * 1.38f);
		DrawPicture(canvas, "ball_shine", x, y, radius * 2 / .91f);
	}

	void Parts::DrawBackButton(Canvas& canvas, float x, float y, float radius, bool isLit) const
	{
		DrawPicture(canvas, isLit ? "ball_lit" : "back_ball", x, y, radius * 2 / (isLit ? .927f : .91f));
		DrawPicture(canvas, "ball_shine", x, y, radius * 2 / .91f);
		DrawPicture(canvas, "back_arrow", x, y, radius * 2.1f);
	}

	float Parts::BesideTabName(float tabHeight)
	{
		return kBeforeTabName + kBeforeTabPicture + kAfterTabPicture * tabHeight / kTabPicturesHeight;
	}

	void Parts::DrawTab(Canvas& canvas, const Box& area, const std::string& text, float textHeight, const std::string& picture,
		bool isLit) const
	{
		const float scale = area.Height() / kTabPicturesHeight;
		const float left = area.left - 17 * scale, right = area.right + 17 * scale, top = area.top - 31 * scale;
		Stretch(canvas, isLit ? "tab_lit" : "tab", left, top, right, scale, 75, 125);
		Stretch(canvas, "tab_gloss", left, top, right, scale, 75, 125);
		if (isLit)
		{
			Stretch(canvas, "tab_frame", left, top, right, scale, 75, 125);
		}
		const float x = area.right - kAfterTabPicture * scale, y = top + 45 * scale;
		DrawPicture(canvas, picture, x, y, 45 * scale);
		DrawPicture(canvas, "ball_shine", x, y, 62 * scale / .91f);
		bold.Draw(canvas, text, area.left + kBeforeTabName, area.top + 43, textHeight, Align::kFrom, kWhite);
	}

	// ---- windows

	// A corner on the left, and the same one mirrored on the right.
	void Parts::DrawCorners(
		Canvas& canvas, const std::string& name, float left, float top, float right, Colour colour) const
	{
		const Box from = {0, 0, kCorner, kCorner};
		canvas.Draw(Find(name), from, {left, top, left + kCorner, top + kCorner}, colour);
		canvas.Save();
		canvas.Mirror(right - kCorner / 2, 0, true, false);
		canvas.Draw(Find(name), from, {right - kCorner, top, right, top + kCorner}, colour);
		canvas.Restore();
	}

	void Parts::DrawWindowEdge(Canvas& canvas, const Box& area) const
	{
		const Picture &side = Find("edge_side"), &low = Find("edge_low");
		DrawCorners(canvas, "edge_square", area.left, area.top, area.right, kWindowEdge);
		DrawCorners(canvas, "edge_round", area.left, area.bottom - kCorner, area.right, kWindowEdge);
		// (without the pictures' outermost pixels, which would show at the joins)
		const Box fromSide = {0, 4, kCorner, 32}, fromLow = {4, 0, 32, kCorner};
		const float top = area.top + kCorner, bottom = area.bottom - kCorner;
		const float left = area.left + kCorner, right = area.right - kCorner;
		canvas.Draw(side, fromSide, {area.left, top, left, bottom}, kWindowEdge);
		canvas.Draw(low, fromLow, {left, bottom, right, area.bottom}, kWindowEdge);
		canvas.Save();
		canvas.Mirror(area.right - kCorner / 2, 0, true, false);
		canvas.Draw(side, fromSide, {right, top, area.right, bottom}, kWindowEdge);
		canvas.Restore();
		canvas.Save();
		canvas.Mirror(0, area.top + kCorner / 2, false, true);
		canvas.Draw(low, fromLow, {left, area.top, right, top}, kWindowEdge);
		canvas.Restore();
	}

	void Parts::DrawPlainWindow(Canvas& canvas, const Box& area) const
	{
		constexpr float kRound = 12, kTitle = 50, kStripe = 1.6f, kStripeStep = 7;
		canvas.FillRoundGradient(area, kRound, {0xD90B4F8C, 0xD90A74B8}, {0, 1});
		canvas.Save();
		canvas.ClipToRound(area, kRound);
		for (float x = area.left - area.Height(); x < area.right; x += kStripeStep)
		{
			canvas.DrawSlant(x, area.bottom, x + area.Height(), area.top, kStripe, 0x12FFFFFF);
		}
		canvas.FillGradient({area.left, area.top, area.right, area.top + kTitle}, {0xE60A2A5C, 0xE6124A86});
		canvas.DrawLine(area.left, area.right, area.top + kTitle, kStripe, 0x9948C4F2);
		canvas.Restore();
		canvas.DrawRoundEdge(area, kRound, 7, 0xFF0A3E74);
		canvas.DrawRoundEdge(area, kRound, 2.4f, 0xFF37B7EA);
	}

	// The window of the game's warnings: see-through blue with fine stripes, square above and round below, a dark band
	// along its edge, and a dark place for the title.
	void Parts::DrawWindow(Canvas& canvas, const Box& area, const std::string& title) const
	{
		if (isPlain)
		{
			DrawPlainWindow(canvas, area);
			bold.DrawFitted(canvas, title, area.MiddleX(), area.top + 34, 19, area.Width() - 40, Align::kRound, kWhite);
			return;
		}
		DrawWindowFilling(canvas, area);
		const Box inside = {
			area.left + kWindowBand, area.top + kTitleBottom + 2, area.right - kWindowBand, area.bottom - kWindowBand};
		canvas.Fill({inside.left, area.top + kWindowBand, inside.right, area.top + kTitleBottom}, kWindowEdge);
		DrawStripes(canvas, inside);
		bold.DrawFitted(canvas, title, area.MiddleX(), area.top + 34, 19, area.Width() - 40, Align::kRound, kWhite);
	}

	void Parts::DrawWindow(Canvas& canvas, const Box& area) const
	{
		DrawWindowFilling(canvas, area);
		DrawStripes(canvas,
			{area.left + kWindowBand, area.top + kWindowBand, area.right - kWindowBand, area.bottom - kWindowBand});
	}

	void Parts::DrawWindowFilling(Canvas& canvas, const Box& area) const
	{
		canvas.Fill({area.left, area.top, area.right, area.bottom - kCorner}, kWindow);
		canvas.Fill({area.left + kCorner, area.bottom - kCorner, area.right - kCorner, area.bottom}, kWindow);
		DrawCorners(canvas, "fill_round", area.left, area.bottom - kCorner, area.right, kWindow);
		DrawWindowEdge(canvas, area);
	}

	void Parts::DrawStripes(Canvas& canvas, const Box& area) const
	{
		const Picture& stripes = Find("stripes");
		canvas.Save();
		canvas.ClipTo(area);
		for (float x = area.left; x < area.right; x += stripes.Width())
		{
			canvas.Draw(stripes, stripes.Whole(), {x, area.top, x + stripes.Width(), area.bottom}, WithAlpha(kStripesShown));
		}
		canvas.Restore();
	}

	void Parts::DrawFilling(Canvas& canvas, const Picture* picture, const Box& place) const
	{
		canvas.Fill(place, 0xFF0A1C52);
		if (picture)
		{
			const float scale = std::max(place.Width() / picture->Width(), place.Height() / picture->Height());
			const float left = (picture->Width() - place.Width() / scale) / 2, top = (picture->Height() - place.Height() / scale) / 2;
			canvas.Draw(*picture, {left, top, left + place.Width() / scale, top + place.Height() / scale}, place);
		}
	}

	void Parts::DrawPlate(Canvas& canvas, const std::string& text, float x, float y, float high, Colour colour) const
	{
		const float half = din.Width(text, high) / 2 + 12;
		canvas.FillRound({x - half, y - high - 7, x + half, y + 8}, 9, 0xC8061238);
		din.Draw(canvas, text, x, y, high, Align::kRound, colour);
	}

	// ---- settings

	void Parts::DrawValue(Canvas& canvas, const Box& area, const std::string& text) const
	{
		if (isPlain)
		{
			canvas.FillRound(area, 4, 0xFF123A9C);
		}
		else
		{
			const float scale = area.Height() / 32;
			Stretch(canvas, "value", area.left, area.top, area.right, scale, 8, 8);
			Stretch(canvas, "value_gloss", area.left, area.top, area.right, scale, 8, 8);
		}
		din.DrawFitted(canvas, text, area.MiddleX(), area.MiddleY() + 6, 17, area.Width() - 28, Align::kRound, kWhite);
	}

	void Parts::DrawArrow(Canvas& canvas, float x, float y, int way, bool isPossible) const
	{
		DrawPicture(canvas, way < 0 ? "left" : "right", x, y, 46, isPossible ? 1 : 60 / 255.f);
	}

	void Parts::DrawSlider(Canvas& canvas, float left, float right, float y, float scale, float litPart) const
	{
		constexpr float kEnd = 6;
		const float top = y - 30 * scale;
		Stretch(canvas, "line", left, top, right, scale, kEnd, kEnd);
		if (litPart > 0)
		{
			canvas.Save();
			canvas.ClipTo({left, top, left + (right - left) * litPart, top + 58 * scale});
			Stretch(canvas, "line_lit", left, top, right, scale, kEnd, kEnd);
			canvas.Restore();
		}
	}

	void Parts::DrawKnob(Canvas& canvas, float x, float y, float scale) const
	{
		DrawPicture(canvas, "knob", x, y, 58 * scale);
	}

	void Parts::DrawThinEdge(Canvas& canvas, const Box& area, Colour colour) const
	{
		constexpr float kEnd = 40;
		const float scale = area.Height() / 80, border = 8 * scale;
		Stretch(canvas, "mark_in", area.left - border, area.top - border, area.right + border, scale, kEnd, kEnd);
		Stretch(canvas, "mark", area.left - border, area.top - border, area.right + border, scale, kEnd, kEnd, colour);
	}

	void Parts::DrawScrollBar(Canvas& canvas, float left, float top, float scale, float position) const
	{
		const Picture &bar = Find("scroll"), &knob = Find("scroll_pill");
		const float knobLeft = left + 6 * scale, knobTop = top + (40 + 332 * std::clamp(position, 0.f, 1.f)) * scale;
		Whole(canvas, "scroll", {left, top, left + bar.Width() * scale, top + bar.Height() * scale});
		Whole(canvas, "scroll_pill",
			{knobLeft, knobTop, knobLeft + knob.Width() * scale, knobTop + knob.Height() * scale});
	}
} // namespace menu
