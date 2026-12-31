#include "test_overlay.h"
#include "app/device_test.h"
#include "game_screen.h"
#include "menu/options.h"
#include "menu/button_page.h"
#include "menu/words.h"
#include "pads.h"
#include <cmath>

using menu::Say;

namespace
{
	constexpr double kEvery = .1; // seconds
	constexpr float kGlide = .3f; // of what is left to go, what the bar moves on each time

	// In the menu's units.
	constexpr float kWide = 560, kTall = 160, kFromTop = 8, kSide = 26;
	constexpr float kBarAt = 104, kBarScale = 1.1f, kKnob = 32; // half of it
	constexpr menu::Colour kBehind = 0xC0062A5C; // so that the texts can be read on snow as well
	constexpr menu::Colour kPaused = 0xA0040C2C;

	// The way out, in the top right corner; and in the middle those to go on and to quit.
	constexpr float kExitFromRight = 72, kExitFromTop = 66, kExitSize = 106, kExitWide = 144, kExitTall = 138;
	constexpr float kSize = 270, kFromMiddle = 170, kMiddle = 360, kLarger = 1.1f; // larger: the one that a controller would press
	constexpr float kWordDown = .2f, kWordRoom = .68f, kWordHigh = 24;             // of the size: under the sign
	constexpr double kFade = .14;

	enum Button
	{
		kNone = -1,
		kExit,
		kResume,
		kQuit,
		kButtons
	};
} // namespace

// While it is paused.
@interface PauseView : UIView
@property(nonatomic) std::function<void(menu::Canvas&)> draw;
@end

@implementation PauseView

- (void)drawRect:(CGRect)area
{
	menu::Canvas canvas(UIGraphicsGetCurrentContext());
	self.draw(canvas);
}

@end

@implementation TestOverlay
{
	std::unique_ptr<menu::Parts> _parts;
	std::unique_ptr<menu::Layout> _layout;
	std::unique_ptr<menu::Picture> _blue[kButtons], _red[kButtons]; // nothing without an iOS version: then a ball stands in for them
	std::function<void(bool)> _ended;
	NSTimer* _timer;
	PauseView* _pause;
	float _shown; // of the bar
	int _pressed, _chosen; // chosen: by a controller
	uint32_t _padBefore;
}

- (instancetype)initOver:(UIView*)view
				pictures:(const std::string&)pictures
				 buttons:(const std::string&)buttons
				   ended:(std::function<void(bool wasStopped)>)ended
{
	if (!(self = [super initWithFrame:view.bounds]))
	{
		return nil;
	}
	self.opaque = NO;
	self.backgroundColor = UIColor.clearColor;
	_pressed = _chosen = kNone;
	_parts = std::make_unique<menu::Parts>(pictures);
	[self loadButtons:buttons];
	const CGSize size = self.bounds.size;
	const UIEdgeInsets taken = view.safeAreaInsets;
	_layout = std::make_unique<menu::Layout>(float(size.width), float(size.height), float(taken.left), float(taken.right));
	_ended = std::move(ended);
	_pause = [[PauseView alloc] initWithFrame:self.bounds];
	_pause.opaque = NO;
	_pause.backgroundColor = UIColor.clearColor;
	_pause.userInteractionEnabled = NO;
	_pause.hidden = YES;
	__weak TestOverlay* const weakSelf = self;
	_pause.draw = [weakSelf](menu::Canvas& canvas) { [weakSelf drawPause:canvas]; };
	[self addSubview:_pause];
	_timer = [NSTimer scheduledTimerWithTimeInterval:kEvery repeats:YES block:^(NSTimer*) { [weakSelf look]; }];
	[NSNotificationCenter.defaultCenter addObserver:self
										   selector:@selector(goAway)
											   name:UIApplicationWillResignActiveNotification
											 object:nil];
	WatchPads([weakSelf] { [weakSelf padChanged]; });
	return self;
}

- (void)loadButtons:(const std::string&)folder
{
	static const char* const kNames[] = {"/exit", "/resume", "/quit"};
	for (int i = 0; !folder.empty() && i < kButtons; ++i)
	{
		_blue[i] = std::make_unique<menu::Picture>(folder + kNames[i] + ".png");
		_red[i] = std::make_unique<menu::Picture>(folder + kNames[i] + "_red.png");
	}
}

- (void)goAway
{
	if (_pause.hidden)
	{
		[self setPaused:true];
	}
}

- (void)look
{
	if (HasDeviceTestEnded())
	{
		[self end:false];
		return;
	}
	const float now = float(TestProgress());
	const float before = _shown;
	_shown = now >= 1 ? 1 : std::max(_shown, _shown + (now - _shown) * kGlide); // (never back, also when there is less to do)
	if (std::lround(before * 1000) != std::lround(_shown * 1000))
	{
		[self setNeedsDisplayInRect:[self rectOf:[self barArea]]];
	}
}

- (void)end:(bool)wasStopped
{
	[_timer invalidate];
	[NSNotificationCenter.defaultCenter removeObserver:self];
	WatchPads([] {});
	[self removeFromSuperview];
	_ended(wasStopped);
}

- (menu::Box)barArea
{
	const float left = _layout->screen.MiddleX() - kWide / 2, top = _layout->screen.top + kFromTop;
	return {left, top, left + kWide, top + kTall};
}

- (menu::Finger)middleOf:(int)button
{
	const menu::Box& screen = _layout->screen;
	if (button == kExit)
	{
		return {screen.right - kExitFromRight, screen.top + kExitFromTop};
	}
	return {screen.MiddleX() + (button == kResume ? -kFromMiddle : kFromMiddle), kMiddle};
}

- (CGRect)rectOf:(const menu::Box&)box
{
	const CGFloat unit = _layout->unit;
	return CGRectMake(box.left * unit, (box.top - _layout->screen.top) * unit, box.Width() * unit, box.Height() * unit);
}

- (void)drawRect:(CGRect)area
{
	menu::Canvas canvas(UIGraphicsGetCurrentContext());
	[self prepare:canvas];
	[self drawBar:canvas];
	[self drawButton:kExit size:kExitSize on:canvas];
}

- (void)prepare:(menu::Canvas&)canvas
{
	const CGContextRef context = UIGraphicsGetCurrentContext();
	CGContextScaleCTM(context, _layout->unit, _layout->unit);
	canvas.Move(0, -_layout->screen.top);
}

- (void)drawPause:(menu::Canvas&)canvas
{
	[self prepare:canvas];
	canvas.Fill(_layout->screen, kPaused);
	for (const int button : {kResume, kQuit})
	{
		const float size = button == _chosen ? kSize * kLarger : kSize;
		const menu::Finger at = [self middleOf:button];
		[self drawButton:button size:size on:canvas];
		_parts->bold.DrawFitted(canvas, Say(button == kResume ? "RESUME" : "QUIT"), at.x, at.y + size * kWordDown + kWordHigh / 2,
			kWordHigh, size * kWordRoom, menu::Align::kRound, menu::kWhite);
	}
}

// A pressed one is red.
- (void)drawButton:(int)button size:(float)size on:(menu::Canvas&)canvas
{
	const menu::Finger at = [self middleOf:button];
	if (const menu::Picture* const picture = (button == _pressed ? _red : _blue)[button].get())
	{
		const float high = size / 2, wide = high * picture->Width() / picture->Height();
		canvas.Draw(*picture, picture->Whole(), {at.x - wide, at.y - high, at.x + wide, at.y + high}, menu::kWhite, true);
		return;
	}
	_parts->DrawBall(canvas, at.x, at.y, size / 2, button == _pressed);
	if (button == kExit)
	{
		_parts->bold.Draw(canvas, "X", at.x, at.y + size * .13f, size * .36f, menu::Align::kRound, menu::kWhite);
	}
}

- (void)drawBar:(menu::Canvas&)canvas
{
	const menu::Box area = [self barArea];
	const float middle = area.MiddleX(), left = area.left + kSide, right = area.right - kSide;
	canvas.FillRound({area.left + 4, area.top + 4, area.right - 4, area.bottom - 4}, 24, kBehind);
	_parts->DrawWindow(canvas, area, Say("DEVICE TEST"));
	const int level = TestLevel();
	const std::string what =
		level < 0 ? Say("Loading the race") : Say("Now testing: %s", {menu::Options::NameOf(std::min(level, menu::kLevels - 1))});
	_parts->din.DrawFitted(canvas, what, middle, area.top + 70, 18, right - left, menu::Align::kRound, menu::kWhite);
	const float knob = left + kKnob + (right - left - 2 * kKnob) * _shown, y = area.top + kBarAt;
	_parts->DrawSlider(canvas, left, right, y, kBarScale, (knob - left) / (right - left));
	_parts->DrawKnob(canvas, knob, y, kBarScale);
	_parts->bold.Draw(canvas, std::to_string(std::lround(_shown * 100)) + "%", knob, y + 6, 16, menu::Align::kRound, menu::kWhite);
	_parts->din.DrawFitted(
		canvas, Say("The game drives by itself."), middle, area.top + 147, 14, right - left, menu::Align::kRound, menu::kSoft);
}

// ---- fingers (it takes all of them, so the game gets none), and a controller

- (int)buttonAt:(UITouch*)touch
{
	const CGPoint at = [touch locationInView:self];
	const float x = float(at.x / _layout->unit), y = float(at.y / _layout->unit) + _layout->screen.top;
	if (_pause.hidden)
	{
		const menu::Box& screen = _layout->screen;
		return x > screen.right - kExitWide && y < screen.top + kExitTall ? kExit : kNone;
	}
	for (const int button : {kResume, kQuit})
	{
		const menu::Finger middle = [self middleOf:button];
		if (std::hypot(x - middle.x, y - middle.y) < kSize / 2)
		{
			return button;
		}
	}
	return kNone;
}

- (void)setPressed:(int)button
{
	_pressed = button;
	[self setNeedsDisplay];
	[_pause setNeedsDisplay];
}

- (void)touchesBegan:(NSSet<UITouch*>*)touches withEvent:(UIEvent*)event
{
	_chosen = kNone;
	[self setPressed:[self buttonAt:touches.anyObject]];
}

- (void)touchesMoved:(NSSet<UITouch*>*)touches withEvent:(UIEvent*)event
{
	if ([self buttonAt:touches.anyObject] != _pressed)
	{
		[self setPressed:kNone];
	}
}

- (void)touchesEnded:(NSSet<UITouch*>*)touches withEvent:(UIEvent*)event
{
	const int pressed = _pressed;
	[self setPressed:kNone];
	[self press:pressed];
}

- (void)touchesCancelled:(NSSet<UITouch*>*)touches withEvent:(UIEvent*)event
{
	[self setPressed:kNone];
}

- (void)press:(int)button
{
	if (button == kQuit)
	{
		[self end:true];
	}
	else if (button != kNone)
	{
		[self setPaused:button == kExit];
	}
}

- (void)padChanged
{
	const uint32_t now = PadNow().pressed, fresh = now & ~_padBefore;
	_padBefore = now;
	const auto isFresh = [fresh](int button) { return (fresh >> button & 1) != 0; }; // (by the numbers of menu::PadChoice)
	const bool isBack = isFresh(13) || isFresh(4);
	if (_pause.hidden)
	{
		if (isBack)
		{
			_chosen = kResume;
			[self setPaused:true];
		}
	}
	else if (isBack)
	{
		[self setPaused:false];
	}
	else if (isFresh(12))
	{
		[self press:_chosen == kNone ? kResume : _chosen];
	}
	else if (isFresh(2) || isFresh(3))
	{
		_chosen = isFresh(2) ? kResume : kQuit;
		[_pause setNeedsDisplay];
	}
}

- (void)setPaused:(bool)isPaused
{
	PauseDeviceTest(isPaused);
	_pause.hidden = !isPaused;
	[_pause setNeedsDisplay];
	if (isPaused)
	{
		_pause.alpha = 0;
		[UIView animateWithDuration:kFade animations:^{ self->_pause.alpha = 1; }];
	}
}

@end
