#include "menu_view.h"
#include "copying_views.h"
#include "menu/question.h"
#include "pads.h"
#include "sound/menu_sound.h"
#include <cmath>
#include <map>
#include <optional>
#include <sstream>

namespace
{
	constexpr double kEntrance = .22; // seconds that a page or a question takes to come in

	int ItemAt(const menu::Items& items, float x, float y)
	{
		for (int i = int(items.all.size()) - 1; i >= 0; --i)
		{
			if (items.all[size_t(i)].area.Has(x, y))
			{
				return i;
			}
		}
		return -1;
	}

	// The game's own names of its menus' sounds.
	const char *const kNavigate = "Play_FE_Navigate", *const kSelect = "Play_FE_Select", *const kBackSound = "Play_FE_Back";
	const char *const kPage = "Play_Small_Pane_On", *const kPageOff = "Play_Small_Pane_Off";
	const char *const kQuestion = "Play_Blue_Box_Open", *const kQuestionOff = "Play_Blue_Box_Close";

	// The game's whole loading music while the files are copied, the music of its options where there is something to set and as long
	// as the files are not there, else that of its main menu.
	const char* MusicOf(menu::Pages& pages)
	{
		const menu::Page page = pages.Current();
		const bool isOptions = page == menu::Page::kSettings || page == menu::Page::kTest || page == menu::Page::kMods ||
							   page == menu::Page::kMod || page == menu::Page::kFiles || !pages.GameFiles().isReady;
		return pages.IsCopying() ? "Loading" : isOptions ? "Options" : "MainMenu";
	}

	// The logo's entrance as the game's title screen has it, taken from there picture by picture: second, turned by (degrees),
	// size. The Android app has the same (HomePage.java).
	const float kLogoEntrance[][3] = {{0, 0, 0}, {.1f, 180, .27f}, {.2f, 365, .52f}, {.3f, 560, .8f}, {.333f, 627, .9f},
		{.38f, 690, 1}, {.433f, 723, 1}, {.467f, 728, 1}, {.5f, 723, 1}, {.533f, 718, 1}, {.567f, 714, 1}, {.6f, 718, 1},
		{.633f, 721, 1}, {.667f, 724, 1}, {.7f, 721, 1}, {.733f, 717, 1}, {.767f, 716, 1}, {.8f, 718, 1}, {.85f, 719.3f, 1},
		{.9f, 720, 1}};

	// Where a controller can go: an item of the page or of its list, with its place on the page.
	struct Place
	{
		bool isInList;
		int number;
		menu::Box area;
		bool isInPanel;
	};

	// The nearest one in a direction, of which one is 0 and the other 1 or -1, on this side of the panel's edge.
	const Place* Nearest(const std::vector<Place>& places, const Place& from, int across, int down)
	{
		const Place* nearest = nullptr;
		float least = 1e9f;
		for (const Place& to : places)
		{
			if (to.isInPanel != from.isInPanel || (to.isInList == from.isInList && to.number == from.number))
			{
				continue;
			}
			const menu::Box &a = from.area, &b = to.area;
			float ahead, beside;
			bool isBeyond; // not over or under it, but only wider
			if (across)
			{
				ahead = float(across) * (b.MiddleX() - a.MiddleX());
				beside = std::max(0.f, std::max(b.top - a.bottom, a.top - b.bottom));
				isBeyond = across > 0 ? b.left > a.MiddleX() : b.right < a.MiddleX();
			}
			else
			{
				ahead = float(down) * (b.MiddleY() - a.MiddleY());
				beside = std::max(0.f, std::max(b.left - a.right, a.left - b.right));
				isBeyond = down > 0 ? b.top > a.MiddleY() : b.bottom < a.MiddleY();
			}
			const float distance = ahead + beside * 3;
			if (isBeyond && distance < least)
			{
				least = distance;
				nearest = &to;
			}
		}
		return nearest;
	}
} // namespace

// ---- something that is drawn by a function

@interface DrawnView : UIView
@property(nonatomic) std::function<void(menu::Canvas&)> draw;
@property(nonatomic) float unit;
@end

@implementation DrawnView

- (instancetype)initWithFrame:(CGRect)frame
{
	if (self = [super initWithFrame:frame])
	{
		self.opaque = NO;
		self.backgroundColor = UIColor.clearColor;
		self.userInteractionEnabled = NO;
	}
	return self;
}

- (void)drawRect:(CGRect)area
{
	const CGContextRef context = UIGraphicsGetCurrentContext();
	CGContextScaleCTM(context, self.unit, self.unit);
	menu::Canvas canvas(context);
	self.draw(canvas);
}

@end

// ---- the start screen

// A piece of a long list, and what there was to see when it was drawn (PageView::LookOf).
struct ListPiece
{
	DrawnView* view;
	std::string look;
};

@interface MenuView () <UIScrollViewDelegate>
@end

@implementation MenuView
{
	std::unique_ptr<menu::Parts> _parts;
	std::unique_ptr<menu::Layout> _layout;
	std::unique_ptr<menu::Pages> _pages;
	const menu::Options* _options;

	UIImageView *_background, *_clearBackground, *_logo;
	DrawnView *_page, *_list, *_bar, *_asked;
	UIView *_slotMachine, *_savingIcon; // while the files are copied
	CFTimeInterval _restsUntil;
	UIView* _shade; // behind a question
	UIScrollView *_scroll, *_credits;
	std::map<int, DrawnView*> _creditPieces; // those that can be seen, by their number
	std::map<int, ListPiece> _listPieces;    // the same, of a list that is drawn in pieces

	menu::Page _shownPage;
	int _shownList, _shownQuestion;
	NSTimer* _cursor; // as long as the player types something

	// a finger
	std::vector<UITouch*> _fingers; // that are on the page with the touch buttons
	float _fingerFrom;
	std::optional<menu::Item> _sliding;

	// the credits
	CADisplayLink* _roll;
	double _position, _pace; // how far they are, and the part of their speed that they have
	CFTimeInterval _rollsFrom;

	// a controller
	uint32_t _padBefore;
	NSTimer* _repeat;
	NSTimer* _padScroll; // as long as its right stick is held
}

- (instancetype)initOver:(UIView*)view
				pictures:(const std::string&)pictures
				 options:(menu::Options&)options
					host:(menu::Host)host
{
	if (!(self = [super initWithFrame:view.bounds]))
	{
		return nil;
	}
	self.multipleTouchEnabled = YES;
	_options = &options;
	_parts = pictures.empty() ? std::make_unique<menu::Parts>() : std::make_unique<menu::Parts>(pictures);
	const CGSize size = self.bounds.size;
	const UIEdgeInsets taken = view.safeAreaInsets;
	_layout = std::make_unique<menu::Layout>(float(size.width), float(size.height), float(taken.left), float(taken.right));
	__weak MenuView* const weakSelf = self;
	host.showMod = [weakSelf](const mods::ModPointer& mod) { [weakSelf showMod:mod]; };
	_pages = std::make_unique<menu::Pages>(*_parts, options, *_layout, std::move(host), MakeMenuSound);
	[self addViews];
	[self renew];
	[self bringLogo];
	[self playTaps];
	return self;
}

- (menu::Pages&)pages
{
	return *_pages;
}

- (CGRect)rectOf:(const menu::Box&)box
{
	const CGFloat unit = _layout->unit;
	return CGRectMake(box.left * unit, (box.top - _layout->screen.top) * unit, box.Width() * unit, box.Height() * unit);
}

- (UIImageView*)pictureOf:(const menu::Box&)box drawn:(const std::function<void(menu::Canvas&)>&)draw
{
	const CGRect frame = [self rectOf:box];
	const float unit = _layout->unit;
	UIGraphicsImageRenderer* const renderer = [[UIGraphicsImageRenderer alloc] initWithSize:frame.size];
	UIImage* const image = [renderer imageWithActions:^(UIGraphicsImageRendererContext* context) {
		CGContextScaleCTM(context.CGContext, unit, unit);
		CGContextTranslateCTM(context.CGContext, -box.left, -box.top);
		menu::Canvas canvas(context.CGContext);
		draw(canvas);
	}];
	UIImageView* const view = [[UIImageView alloc] initWithImage:image];
	view.frame = frame;
	return view;
}

- (DrawnView*)drawnOver:(UIView*)parent by:(std::function<void(menu::Canvas&)>)draw
{
	DrawnView* const view = [[DrawnView alloc] initWithFrame:parent.bounds];
	view.unit = _layout->unit;
	view.draw = std::move(draw);
	[parent addSubview:view];
	return view;
}

- (void)addLogo
{
	const menu::Box screen = _layout->screen;
	const menu::Parts* const parts = _parts.get();
	const float high = _pages->home.LogoHeight();
	const menu::Box logo = {screen.MiddleX() - high, menu::HomePage::kLogoY - high / 2, screen.MiddleX() + high,
		menu::HomePage::kLogoY + high / 2};
	_logo = [self pictureOf:logo
					  drawn:[=](menu::Canvas& canvas)
					  { parts->DrawPicture(canvas, "logo", logo.MiddleX(), logo.MiddleY(), high); }];
	[self addSubview:_logo];
}

- (void)addViews
{
	const menu::Box screen = _layout->screen;
	const menu::Parts* const parts = _parts.get();
	menu::Pages* const pages = _pages.get();

	_background = [self pictureOf:screen drawn:[=](menu::Canvas& canvas) { parts->DrawBackground(canvas, screen); }];
	[self addSubview:_background];

	if (!parts->isPlain)
	{
		[self addLogo];
	}
	_page = [self drawnOver:self
						 by:[=](menu::Canvas& canvas)
						 {
							 canvas.Move(0, -screen.top);
							 pages->Draw(canvas);
						 }];

	_scroll = [UIScrollView new];
	_scroll.delegate = self;
	_scroll.showsVerticalScrollIndicator = NO;
	_scroll.bounces = NO;
	[_scroll addGestureRecognizer:[[UITapGestureRecognizer alloc] initWithTarget:self action:@selector(tapList:)]];
	[self addSubview:_scroll];
	_list = [self drawnOver:_scroll by:[=](menu::Canvas& canvas) { pages->DrawList(canvas); }];

	_credits = [[UIScrollView alloc] initWithFrame:self.bounds];
	_credits.delegate = self;
	_credits.showsVerticalScrollIndicator = NO;
	_credits.bounces = NO;
	_credits.contentInsetAdjustmentBehavior = UIScrollViewContentInsetAdjustmentNever;
	_credits.hidden = YES;
	const CGFloat unit = _layout->unit, height = pages->credits.Count() * menu::CreditsPage::kLineHeight * unit;
	const CGFloat first = pages->credits.TopAt(menu::CreditsPage::kStart) * unit;
	const CGFloat last = pages->credits.TopAt(pages->credits.End()) * unit;
	_credits.contentSize = CGSizeMake(self.bounds.size.width, height);
	_credits.contentInset = UIEdgeInsetsMake(-first, 0, last - height + self.bounds.size.height, 0);
	[self addSubview:_credits];

	__weak MenuView* const weakSelf = self;
	_bar = [self drawnOver:self
						by:[=](menu::Canvas& canvas)
						{
							if (parts->isPlain) // (also what is hidden is drawn)
							{
								return;
							}
							const float scale = pages->Current() == menu::Page::kCredits
													? 1
													: (pages->ListBar().Height() - 6) / 451;
							parts->DrawScrollBar(canvas, 0, 0, scale, [weakSelf scrolledPart]);
						}];

	_shade = [[UIView alloc] initWithFrame:self.bounds];
	_shade.backgroundColor = [UIColor colorWithRed:2 / 255. green:8 / 255. blue:34 / 255. alpha:186 / 255.];
	_shade.userInteractionEnabled = NO;
	_shade.hidden = YES;
	[self addSubview:_shade];
	_asked = [self drawnOver:self
						  by:[=](menu::Canvas& canvas)
						  {
							  canvas.Move(0, -screen.top);
							  pages->DrawAsked(canvas);
						  }];
}

- (float)scrolledPart
{
	if (_pages->Current() == menu::Page::kCredits)
	{
		return float(_position / _pages->credits.End());
	}
	return float(_scroll.contentOffset.y / std::max(_scroll.contentSize.height - _scroll.bounds.size.height, 1.));
}

- (void)rest
{
	_restsUntil = CACurrentMediaTime() + .8;
	[self setPressed:-1];
}

- (void)renewProgress
{
	[_page setNeedsDisplay];
}

// The slot machine and the icon that turns, as long as the files are copied.
- (void)renewCopying
{
	const bool isShown = _pages->IsCopying() && !_pages->IsPlain();
	if (isShown && !_slotMachine)
	{
		_slotMachine = [[SlotMachineView alloc] initWithFrame:[self rectOf:_pages->copying.SlotMachineArea()]
														parts:_parts.get()
													  machine:&_pages->slotMachine];
		_savingIcon = [[SavingIconView alloc] initWithFrame:[self rectOf:_pages->copying.IconArea()] parts:_parts.get()];
		[self insertSubview:_slotMachine aboveSubview:_page];
		[self insertSubview:_savingIcon aboveSubview:_page];
	}
	else if (!isShown)
	{
		[_slotMachine removeFromSuperview];
		[_savingIcon removeFromSuperview];
		_slotMachine = _savingIcon = nil;
	}
}

- (void)renew
{
	const menu::Page page = _pages->Current();
	const bool isNewPage = page != _shownPage;
	_shownPage = page;
	_logo.hidden = page != menu::Page::kHome;
	const bool isClear = page == menu::Page::kButtons;
	if (isClear && !_clearBackground)
	{
		const menu::Box screen = _layout->screen;
		const menu::Parts* const parts = _parts.get();
		_clearBackground =
			[self pictureOf:screen drawn:[=](menu::Canvas& canvas) { parts->DrawClearBackground(canvas, screen); }];
		[self insertSubview:_clearBackground aboveSubview:_background];
	}
	_clearBackground.hidden = !isClear;
	[self renewList];
	if (isNewPage && _pages->BeginsInList())
	{
		[self drawListNow]; // (the line at the bottom tells of the first thing in it, which would still be that of the page before)
	}
	[self renewCopying];
	[_page setNeedsDisplay];
	TurnMenuMusic(MusicOf(*_pages));
	if (isNewPage)
	{
		MakeMenuSound(page == menu::Page::kHome ? kPageOff : kPage);
		[self showCredits:page == menu::Page::kCredits];
		[self slideIn];
	}
	_bar.hidden = page != menu::Page::kCredits &&
				  (_scroll.hidden || _scroll.contentSize.height <= _scroll.bounds.size.height);
	[self renewQuestion];
}

- (void)renewList
{
	_scroll.hidden = !_pages->HasList();
	if (_scroll.hidden)
	{
		_pages->listItems.all.clear();
		[self forgetListPieces];
		return;
	}
	const menu::Box list = _pages->ListArea();
	const CGFloat height = _pages->ListHeight() * _layout->unit;
	_scroll.frame = [self rectOf:list];
	const bool isInPieces = _pages->IsListInPieces();
	_scroll.contentSize = CGSizeMake(_scroll.bounds.size.width, height);
	_bar.frame = [self rectOf:_pages->ListBar()];
	if (_shownList != _pages->ListNumber())
	{
		[self forgetListPieces];
		const CGFloat lowest = std::max(height - _scroll.bounds.size.height, 0.);
		_scroll.contentOffset = CGPointMake(0, std::min(CGFloat(_pages->ListStart() * _layout->unit), lowest));
	}
	_shownList = _pages->ListNumber();
	_list.hidden = isInPieces;
	if (isInPieces)
	{
		[self showListPieces];
	}
	else
	{
		_list.frame = CGRectMake(0, 0, _scroll.bounds.size.width, height);
		[_list setNeedsDisplay];
	}
	[_bar setNeedsDisplay];
}

// ---- a long list, a piece at a time

- (void)forgetListPieces
{
	for (const auto& [number, piece] : _listPieces)
	{
		[piece.view removeFromSuperview];
	}
	_listPieces.clear();
}

// Makes those that can be seen, and draws those anew in which something is different now.
- (void)showListPieces
{
	constexpr float kHeight = 190;
	const CGFloat unit = _layout->unit, scale = self.window.screen.scale ?: UIScreen.mainScreen.scale;
	const CGFloat height = std::round(kHeight * unit * scale) / scale; // (whole pixels, or it would not be sharp)
	const CGFloat top = _scroll.contentOffset.y, bottom = top + _scroll.bounds.size.height;
	const int first = std::max(int(std::floor(top / height)), 0);
	const int last = int(std::ceil(std::min(bottom, _scroll.contentSize.height) / height)) - 1;
	for (auto piece = _listPieces.begin(); piece != _listPieces.end();)
	{
		const bool isSeen = piece->first >= first && piece->first <= last;
		if (!isSeen)
		{
			[piece->second.view removeFromSuperview];
		}
		piece = isSeen ? std::next(piece) : _listPieces.erase(piece);
	}
	menu::Pages* const pages = _pages.get();
	for (int number = first; number <= last; ++number)
	{
		const float from = float(number * height / unit);
		const menu::Box part = {0, from, float(_scroll.bounds.size.width / unit), from + float(height / unit)};
		ListPiece& piece = _listPieces[number];
		const std::string look = pages->LookOf(part) + [self aimIn:part];
		if (!piece.view)
		{
			piece.view = [self drawnOver:_scroll
									  by:[=](menu::Canvas& canvas)
									  {
										  canvas.Move(0, -from);
										  pages->DrawList(canvas);
									  }];
			piece.view.layer.drawsAsynchronously = YES; // (or the scrolling waits for it)
			piece.view.frame = CGRectMake(0, number * height, _scroll.bounds.size.width, height);
		}
		else if (piece.look != look)
		{
			[piece.view setNeedsDisplay];
		}
		piece.look = look;
	}
}

// The item of the list that a controller is at, when it is in this part.
- (std::string)aimIn:(const menu::Box&)part
{
	constexpr float kEdge = 10;
	const menu::Items& items = _pages->listItems;
	const bool isAimed = items.aimed >= 0 && items.aimed < int(items.all.size());
	const menu::Box area = isAimed ? items.all[size_t(items.aimed)].area : menu::Box{};
	const bool isHere = isAimed && area.bottom + kEdge > part.top && area.top - kEdge < part.bottom;
	return isHere ? "at " + std::to_string(items.aimed) : "";
}

- (void)redrawList
{
	_pages->IsListInPieces() ? [self showListPieces] : [_list setNeedsDisplay];
}

// Draws it now, which tells what can be pressed in it.
- (void)drawListNow
{
	[_list.layer displayIfNeeded];
	for (const auto& [number, piece] : _listPieces)
	{
		[piece.view.layer displayIfNeeded];
	}
}

- (void)showMod:(const mods::ModPointer&)mod
{
	_pages->ShowMod(mod, float(_scroll.contentOffset.y / _layout->unit));
}

- (void)renewQuestion
{
	const bool isAsking = _pages->IsAsking();
	_shade.hidden = !isAsking;
	[_asked setNeedsDisplay];
	[self blinkCursor:_pages->IsTyping()];
	if (!isAsking || _shownQuestion == _pages->QuestionNumber())
	{
		return;
	}
	_shownQuestion = _pages->QuestionNumber();
	MakeMenuSound(kQuestion);
	_shade.alpha = 0;
	_asked.alpha = 0;
	_asked.transform = CGAffineTransformMakeScale(.9, .9);
	[UIView animateWithDuration:kEntrance
						  delay:0
						options:UIViewAnimationOptionCurveEaseOut | UIViewAnimationOptionAllowUserInteraction
					 animations:^{
						 self->_shade.alpha = 1;
						 self->_asked.alpha = 1;
						 self->_asked.transform = CGAffineTransformIdentity;
					 }
					 completion:nil];
}

- (void)blinkCursor:(bool)isTyping
{
	if (isTyping == (_cursor != nil))
	{
		return;
	}
	[_cursor invalidate];
	if (!isTyping)
	{
		[self.superview endEditing:YES]; // (the keyboard goes)
	}
	__weak MenuView* const weakSelf = self;
	_cursor = isTyping ? [NSTimer scheduledTimerWithTimeInterval:menu::kCursorBlink / 1000.
														 repeats:YES
														   block:^(NSTimer*) { [weakSelf renewTyped]; }]
					   : nil;
}

- (void)renewTyped
{
	[_asked setNeedsDisplay];
}

- (void)answer:(int)button
{
	[_asked.layer displayIfNeeded];
	[self press:false number:_pages->ItemOfButton(button) step:0];
}

- (int)ask:(const menu::Question&)question
{
	const bool usesPad = [self usesPad];
	_pages->Ask(question);
	[self renew];
	if (usesPad)
	{
		[self aimAtPageMain];
	}
	return _pages->QuestionNumber();
}

- (bool)close:(int)question
{
	const bool wasThere = _pages->Close(question);
	[self renew];
	return wasThere;
}

- (void)bringLogo
{
	constexpr double kWait = .35; // (iOS is still opening the app at first)
	NSMutableArray* const changes = [NSMutableArray new];
	NSMutableArray* const times = [NSMutableArray new];
	const float whole = kLogoEntrance[std::size(kLogoEntrance) - 1][0];
	for (const auto& [second, degrees, size] : kLogoEntrance)
	{
		const CATransform3D turned = CATransform3DMakeRotation(degrees * M_PI / 180, 0, 0, 1);
		[changes addObject:[NSValue valueWithCATransform3D:CATransform3DScale(turned, size, size, 1)]];
		[times addObject:@(second / whole)];
	}
	CAKeyframeAnimation* const entrance = [CAKeyframeAnimation animationWithKeyPath:@"transform"];
	entrance.values = changes;
	entrance.keyTimes = times;
	entrance.duration = whole;
	entrance.beginTime = CACurrentMediaTime() + kWait;
	entrance.fillMode = kCAFillModeBackwards;
	[_logo.layer addAnimation:entrance forKey:nil];
}

// A page comes in from beside its place, as the game's do.
- (void)slideIn
{
	const CGFloat shift = 46 * _layout->unit;
	NSMutableArray<UIView*>* const views = [NSMutableArray arrayWithObjects:_page, _scroll, _credits, _bar, nil];
	if (_logo)
	{
		[views addObject:_logo];
	}
	for (UIView* const view in views)
	{
		view.transform = CGAffineTransformMakeTranslation(shift, 0);
	}
	[UIView animateWithDuration:kEntrance
						  delay:0
						options:UIViewAnimationOptionCurveEaseOut | UIViewAnimationOptionAllowUserInteraction
					 animations:^{
						 for (UIView* const view in views)
						 {
							 view.transform = CGAffineTransformIdentity;
						 }
					 }
					 completion:nil];
}

// ---- the credits: they roll by themselves until the player moves them, and are drawn some lines at a time

static constexpr int kPieceLines = 12;

- (void)showCredits:(bool)isShown
{
	_credits.hidden = !isShown;
	UIApplication.sharedApplication.idleTimerDisabled = isShown;
	[_roll invalidate];
	_roll = nil;
	if (!isShown)
	{
		return;
	}
	const float right = _layout->right;
	_bar.frame = [self rectOf:{right - 12, 149, right + 20, 600}];
	_pace = 1;
	_rollsFrom = 0;
	[self placeCreditsAt:menu::CreditsPage::kStart];
	_roll = [CADisplayLink displayLinkWithTarget:self selector:@selector(rollCredits:)];
	[_roll addToRunLoop:NSRunLoop.mainRunLoop forMode:NSRunLoopCommonModes];
}

- (void)rollCredits:(CADisplayLink*)link
{
	constexpr double kRest = 3, kSpeedUp = .6; // seconds that they wait after the player moved them, and take to be at speed again
	const double seconds = std::min(link.targetTimestamp - link.timestamp, .1);
	if (_credits.isTracking || _credits.isDecelerating)
	{
		_rollsFrom = link.timestamp + kRest;
		_pace = 0;
	}
	else if (link.timestamp >= _rollsFrom && !_pages->IsAsking())
	{
		_pace = std::min(1., _pace + seconds / kSpeedUp);
		[self placeCreditsAt:_position + menu::CreditsPage::kSpeed * _pace * seconds];
	}
}

- (void)placeCreditsAt:(double)position
{
	_position = std::clamp(position, double(menu::CreditsPage::kStart), double(_pages->credits.End()));
	_credits.contentOffset = CGPointMake(0, _pages->credits.TopAt(float(_position)) * _layout->unit);
	[self showCreditPieces];
}

- (void)showCreditPieces
{
	const menu::CreditsPage* const credits = &_pages->credits;
	const CGFloat unit = _layout->unit, height = kPieceLines * menu::CreditsPage::kLineHeight * unit;
	const CGFloat top = _credits.contentOffset.y, bottom = top + _credits.bounds.size.height;
	const int first = std::max(int(std::floor(top / height)), 0);
	const int last = std::min(int(std::floor(bottom / height)), (credits->Count() - 1) / kPieceLines);
	for (auto piece = _creditPieces.begin(); piece != _creditPieces.end();)
	{
		const bool isSeen = piece->first >= first && piece->first <= last;
		if (!isSeen)
		{
			[piece->second removeFromSuperview];
		}
		piece = isSeen ? std::next(piece) : _creditPieces.erase(piece);
	}
	const menu::Box area = credits->Area();
	for (int number = first; number <= last; ++number)
	{
		if (!_creditPieces.count(number))
		{
			DrawnView* const piece = [self drawnOver:_credits
												  by:[=](menu::Canvas& canvas)
												  { credits->DrawLines(canvas, number * kPieceLines, kPieceLines); }];
			piece.frame = CGRectMake(area.left * unit, number * height, area.Width() * unit, height);
			_creditPieces[number] = piece;
		}
	}
	[_bar setNeedsDisplay];
}

- (void)scrollViewDidScroll:(UIScrollView*)scroll
{
	if (scroll == _scroll)
	{
		[_bar setNeedsDisplay];
		if (_pages->IsListInPieces())
		{
			[self showListPieces];
		}
	}
	else if (scroll.isTracking || scroll.isDecelerating) // (else it was placed)
	{
		const double begin = _pages->credits.TopAt(0);
		_position = scroll.contentOffset.y / _layout->unit - begin;
		[self showCreditPieces];
	}
}

// ---- fingers. (Those on the list are the scroll view's, as are those on the credits, but for the button back.)

- (menu::Finger)placeOf:(UITouch*)touch
{
	const CGPoint at = [touch locationInView:self];
	const CGFloat unit = _layout->unit;
	return {float(at.x / unit), float(at.y / unit) + _layout->screen.top};
}

- (UIView*)hitTest:(CGPoint)point withEvent:(UIEvent*)event
{
	const float x = float(point.x / _layout->unit), y = float(point.y / _layout->unit) + _layout->screen.top;
	const bool isOnButton = _pages->Current() == menu::Page::kCredits && ItemAt(_pages->items, x, y) >= 0;
	return _pages->IsAsking() || isOnButton ? self : [super hitTest:point withEvent:event];
}

- (menu::Items&)itemsNow
{
	return _pages->IsAsking() ? _pages->questionItems : _pages->items;
}

- (void)setPressed:(int)number
{
	[self itemsNow].pressed = number;
	[_pages->IsAsking() ? _asked : _page setNeedsDisplay];
}

- (bool)isMovingButtons
{
	return _pages->Current() == menu::Page::kButtons && !_pages->IsAsking();
}

- (std::vector<menu::Finger>)fingers
{
	std::vector<menu::Finger> fingers;
	for (UITouch* const& touch : _fingers)
	{
		fingers.push_back([self placeOf:touch]);
	}
	return fingers;
}

- (void)touchesBegan:(NSSet<UITouch*>*)touches withEvent:(UIEvent*)event
{
	[self leavePad];
	if ([self isMovingButtons])
	{
		for (UITouch* const touch in touches)
		{
			_fingers.push_back(touch);
			_pages->buttons.FingersDown([self fingers]);
		}
		[_page setNeedsDisplay];
		return;
	}
	const menu::Finger finger = [self placeOf:touches.anyObject];
	_fingerFrom = finger.x;
	if (CACurrentMediaTime() < _restsUntil)
	{
		return;
	}
	[self setPressed:ItemAt([self itemsNow], finger.x, finger.y)];
}

- (void)touchesMoved:(NSSet<UITouch*>*)touches withEvent:(UIEvent*)event
{
	if (!_fingers.empty())
	{
		_pages->buttons.FingersMoved([self fingers]);
		[_page setNeedsDisplay];
		return;
	}
	const menu::Finger finger = [self placeOf:touches.anyObject];
	const int pressed = [self itemsNow].pressed;
	if (!_sliding && pressed >= 0)
	{
		constexpr float kStart = 6, kBeside = 24; // how far to the side before it slides, and how far beside it a finger counts
		const menu::Item& item = [self itemsNow].all[size_t(pressed)];
		if (item.slide && std::abs(finger.x - _fingerFrom) > kStart && _fingerFrom > item.slideFrom - kBeside &&
			_fingerFrom < item.slideTo + kBeside)
		{
			_sliding = item;
		}
		else if (!item.area.Has(finger.x, finger.y))
		{
			[self setPressed:-1];
		}
	}
	if (_sliding)
	{
		[self slideTo:finger.x];
	}
}

- (void)slideTo:(float)x
{
	_sliding->slide(std::clamp((x - _sliding->slideFrom) / (_sliding->slideTo - _sliding->slideFrom), 0.f, 1.f));
	[_page setNeedsDisplay];
}

- (void)touchesEnded:(NSSet<UITouch*>*)touches withEvent:(UIEvent*)event
{
	if (!_fingers.empty())
	{
		[self liftFingers:touches isCancelled:false];
		return;
	}
	const menu::Finger finger = [self placeOf:touches.anyObject];
	const int pressed = [self itemsNow].pressed;
	[self setPressed:-1];
	if (!_sliding && pressed >= 0)
	{
		const menu::Item& item = [self itemsNow].all[size_t(pressed)];
		if (!item.slide)
		{
			[self press:false number:pressed step:0];
			return;
		}
		_sliding = item;
		[self slideTo:finger.x];
	}
	if (_sliding)
	{
		_sliding->slid();
		_sliding.reset();
	}
}

- (void)touchesCancelled:(NSSet<UITouch*>*)touches withEvent:(UIEvent*)event
{
	if (!_fingers.empty())
	{
		[self liftFingers:touches isCancelled:true];
	}
	_sliding.reset();
	[self setPressed:-1];
}

- (void)liftFingers:(NSSet<UITouch*>*)touches isCancelled:(bool)isCancelled
{
	_fingers.erase(std::remove_if(_fingers.begin(), _fingers.end(), [&](UITouch* touch) { return [touches containsObject:touch]; }),
		_fingers.end());
	_pages->buttons.FingersUp([self fingers], isCancelled);
	[self renew]; // (it may have been the button that ends it)
}

// A press gives a tap, as strong as the player chose for the device; when that is what was changed, its own trial is there already.
- (void)press:(bool)isInList number:(int)number step:(int)step
{
	const int shakeBefore = _options->TouchShake();
	const menu::Items& items = _pages->IsAsking() ? _pages->questionItems : isInList ? _pages->listItems : _pages->items;
	const menu::Item& item = items.all[size_t(number)];
	if (!item.isSilent)
	{
		MakeMenuSound(_pages->IsAsking() ? kQuestionOff : step || item.isChoice ? kNavigate : kSelect);
	}
	if (_pages->IsAsking())
	{
		const auto press = _pages->questionItems.all[size_t(number)].press; // (they are made anew by it)
		press();
	}
	else
	{
		_pages->Press(isInList, number, step);
	}
	if (_options->TouchShake() == shakeBefore)
	{
		TapDevice(shakeBefore);
	}
	[self renew];
}

- (void)tapList:(UITapGestureRecognizer*)tap
{
	[self leavePad];
	const CGPoint at = [tap locationInView:_scroll];
	const float x = float(at.x) / _layout->unit, y = float(at.y) / _layout->unit;
	const int number = ItemAt(_pages->listItems, x, y);
	if (number >= 0)
	{
		constexpr float kArrow = 66;
		const menu::Item& item = _pages->listItems.all[size_t(number)];
		const int step = !item.step										 ? 0
						 : x >= item.higherFrom								 ? 1
						 : x >= item.lowerUntil - kArrow && x < item.lowerUntil ? -1
																				 : 0;
		[self press:true number:number step:step];
	}
}

// ---- a controller

- (std::vector<Place>)places
{
	std::vector<Place> places;
	const menu::Items& items = [self itemsNow];
	for (int i = 0; i < int(items.all.size()); ++i)
	{
		if (!items.all[size_t(i)].isForFingers)
		{
			places.push_back({false, i, items.all[size_t(i)].area, items.all[size_t(i)].isInPanel});
		}
	}
	if (_pages->IsAsking() || _scroll.hidden)
	{
		return places;
	}
	const menu::Box list = _pages->ListArea();
	const float down = list.top - float(_scroll.contentOffset.y / _layout->unit);
	for (int i = 0; i < int(_pages->listItems.all.size()); ++i)
	{
		const menu::Item& item = _pages->listItems.all[size_t(i)];
		const menu::Box area = {item.area.left + list.left, item.area.top + down, item.area.right + list.left, item.area.bottom + down};
		places.push_back({true, i, area, item.isInPanel});
	}
	return places;
}

- (bool)usesPad
{
	return [self itemsNow].usesPad;
}

- (void)setUsesPad:(bool)usesPad
{
	for (menu::Items* const items : {&_pages->items, &_pages->listItems, &_pages->questionItems})
	{
		items->usesPad = usesPad;
		items->aimed = usesPad ? items->aimed : -1;
	}
}

- (void)aimAt:(int)number inList:(bool)isInList
{
	[self setUsesPad:true];
	menu::Items& items = [self itemsNow];
	items.aimed = isInList ? -1 : number;
	_pages->listItems.aimed = isInList ? number : -1;
	if (isInList)
	{
		[self drawListNow];
		const menu::Box area = _pages->listItems.all[size_t(number)].area;
		const CGFloat unit = _layout->unit, room = 8 * unit;
		[_scroll scrollRectToVisible:CGRectMake(0, area.top * unit - room, 1, area.Height() * unit + 2 * room) animated:NO];
	}
	[_page setNeedsDisplay];
	[self redrawList];
	[_asked setNeedsDisplay];
}

- (void)leavePad
{
	[self setUsesPad:false];
	[_page setNeedsDisplay];
	[self redrawList];
}

// By the numbers of menu::PadChoice.
enum PadButton : uint32_t
{
	kUp = 1u << 0 | 1u << 21,
	kDown = 1u << 1 | 1u << 20,
	kLeft = 1u << 2 | 1u << 18,
	kRight = 1u << 3 | 1u << 19,
	kPress = 1u << 12 | 1u << 4,
	kBack = 1u << 13,
	kScrollDown = 1u << 24,
	kScrollUp = 1u << 25
};

- (void)padChanged
{
	const bool isForPage = _pages->Current() == menu::Page::kPads && !_pages->IsAsking();
	const bool isTaken = isForPage && _pages->pads.TakePad();
	if (isForPage)
	{
		[_page setNeedsDisplay];
		[self renewList];
	}
	const uint32_t now = [self padNow];
	[self scrollAsPadHas:now];
	const uint32_t fresh = now & ~_padBefore;
	_padBefore = now;
	[_repeat invalidate];
	_repeat = nil;
	if (isTaken || !fresh)
	{
		return;
	}
	[self padPressed:fresh];
	const uint32_t ways = fresh & (kUp | kDown | kLeft | kRight);
	if (ways)
	{
		__weak MenuView* const weakSelf = self;
		_repeat = [NSTimer scheduledTimerWithTimeInterval:.12 repeats:YES block:^(NSTimer*) { [weakSelf padPressed:ways]; }];
		_repeat.fireDate = [NSDate dateWithTimeIntervalSinceNow:.45];
	}
}

// What the maker of a mod wrote can be longer than there is room for, and there is nothing in it for a controller to go to.
- (void)scrollAsPadHas:(uint32_t)buttons
{
	constexpr double kSpeed = 600, kEvery = 1 / 60.; // units a second
	const int way = buttons & kScrollDown ? 1 : buttons & kScrollUp ? -1 : 0;
	[_padScroll invalidate];
	_padScroll = nil;
	if (!way || _pages->Current() != menu::Page::kMod || _pages->IsAsking())
	{
		return;
	}
	__weak MenuView* const weakSelf = self;
	_padScroll = [NSTimer scheduledTimerWithTimeInterval:kEvery
												 repeats:YES
												   block:^(NSTimer*) { [weakSelf scrollBy:way * kSpeed * kEvery]; }];
}

// down: in the menu's units.
- (void)scrollBy:(double)down
{
	const CGFloat lowest = std::max(_scroll.contentSize.height - _scroll.bounds.size.height, 0.);
	_scroll.contentOffset = CGPointMake(0, std::clamp(_scroll.contentOffset.y + down * _layout->unit, 0., lowest));
}

- (uint32_t)padNow
{
	return _pages->PadNow().pressed;
}

- (void)padPressed:(uint32_t)buttons
{
	if (CACurrentMediaTime() < _restsUntil)
	{
		return;
	}
	if (buttons & kBack)
	{
		[self padBack];
		return;
	}
	const int across = buttons & kRight ? 1 : buttons & kLeft ? -1 : 0;
	const int down = across ? 0 : buttons & kDown ? 1 : buttons & kUp ? -1 : 0;
	if (![self usesPad]) // (the first press only shows where it is)
	{
		[self aimAtPageMain];
		return;
	}
	const bool isInList = [self itemsNow].aimed < 0;
	const int number = isInList ? _pages->listItems.aimed : [self itemsNow].aimed;
	if (buttons & kPress)
	{
		[self padPress:isInList number:number];
		return;
	}
	if (_pages->Current() == menu::Page::kCredits && down && !_pages->IsAsking())
	{
		constexpr double kStep = 190;
		_rollsFrom = CACurrentMediaTime() + 3;
		_pace = 0;
		[self placeCreditsAt:_position + down * kStep];
		return;
	}
	const std::vector<Place> places = [self places];
	const auto now = std::find_if(places.begin(), places.end(),
		[&](const Place& place) { return place.isInList == isInList && place.number == number; });
	if (now == places.end() || (!across && !down))
	{
		return;
	}
	const menu::Item& item = (isInList ? _pages->listItems : [self itemsNow]).all[size_t(number)];
	if (across && item.step)
	{
		[self press:isInList number:number step:across];
	}
	else if (const Place* const next = Nearest(places, *now, across, down))
	{
		MakeMenuSound(kNavigate);
		TapDevice(_options->TouchShake());
		[self aimAt:next->number inList:next->isInList];
	}
}

// A level's button leads into its list.
- (void)padPress:(bool)isInList number:(int)number
{
	const menu::Page page = _pages->Current();
	const bool wasAsking = _pages->IsAsking(), hadWholeScreen = _pages->HasWholeScreen();
	[self press:isInList number:number step:0];
	if (page == menu::Page::kMod && hadWholeScreen != _pages->HasWholeScreen())
	{
		[self aimAtPicture];
	}
	else if (wasAsking || _pages->IsAsking() || page != _pages->Current())
	{
		[self aimAtPageMain];
	}
	else if (page == menu::Page::kSettings && !isInList && number <= menu::kLevels)
	{
		[self aimAt:0 inList:true];
	}
}

// Of a mod: on its page, or on the whole screen.
- (void)aimAtPicture
{
	[_page.layer displayIfNeeded];
	[self aimAt:_pages->HasWholeScreen() ? 0 : _pages->mod.PictureItem() inList:false];
}

// Where a page or a question begins.
- (void)aimAtPageMain
{
	[_page.layer displayIfNeeded];
	[_asked.layer displayIfNeeded];
	const bool isInList = !_pages->IsAsking() && _pages->BeginsInList();
	[self aimAt:_pages->IsAsking() || isInList ? 0 : _pages->MainItem() inList:isInList];
}

- (void)padBack
{
	MakeMenuSound(kBackSound);
	const bool isInPanel = _pages->listItems.aimed >= 0 && _pages->Current() == menu::Page::kSettings;
	const menu::Page from = _pages->Current();
	const bool wasPicture = from == menu::Page::kMod && _pages->HasWholeScreen() && !_pages->IsAsking();
	if (!isInPanel)
	{
		_pages->GoBack();
		[self renew];
	}
	if (wasPicture)
	{
		[self aimAtPicture];
		return;
	}
	if (from == _pages->Current())
	{
		[self aimAtPageMain];
		return;
	}
	// where that page was opened
	constexpr int kSettingsTab = 1, kModsTab = 2, kFilesTab = 3, kButtonsRow = 1, kPadsRow = 3, kCreditsRow = 4;
	[_page.layer displayIfNeeded];
	switch (from)
	{
	case menu::Page::kButtons:
	case menu::Page::kPads:
		[self aimAt:from == menu::Page::kPads ? kPadsRow : kButtonsRow inList:true];
		break;
	case menu::Page::kCredits:
		[self aimAt:kCreditsRow inList:true];
		break;
	case menu::Page::kTest:
		[self aimAtPageMain];
		break;
	case menu::Page::kMod:
		[self aimAt:_pages->BeginsInList() ? _pages->mods.Opened() : 0 inList:_pages->BeginsInList()];
		break;
	case menu::Page::kMods:
		[self aimAt:kModsTab inList:false];
		break;
	default:
		[self aimAt:from == menu::Page::kFiles ? kFilesTab : kSettingsTab inList:false];
	}
}

// ---- for testing: SASRT_MENUTAPS=x,y;x,y;... taps there by itself, in the menu's units, one after another; x,y>x,y drags a touch
// button, or the list; and left, right, up, down, press, back or scroll is done as by a controller

- (void)playTaps
{
	const char* const wanted = getenv("SASRT_MENUTAPS");
	std::istringstream taps(wanted ? wanted : "");
	double second = 2;
	for (std::string tap; std::getline(taps, tap, ';'); second += 1.5)
	{
		static const std::map<std::string, uint32_t> s_buttons = {{"left", kLeft}, {"right", kRight}, {"up", kUp}, {"down", kDown},
			{"press", kPress}, {"back", kBack}, {"scroll", kScrollDown}};
		const auto button = s_buttons.find(tap);
		if (button != s_buttons.end())
		{
			const uint32_t pressed = button->second;
			dispatch_after(dispatch_time(DISPATCH_TIME_NOW, int64_t(second * NSEC_PER_SEC)), dispatch_get_main_queue(), ^{
				[self scrollAsPadHas:pressed];
				[self padPressed:pressed];
			});
			continue;
		}
		menu::Finger from = {}, to = {};
		const int count = sscanf(tap.c_str(), "%f,%f>%f,%f", &from.x, &from.y, &to.x, &to.y);
		if (count >= 2)
		{
			to = count == 4 ? to : from;
			dispatch_after(dispatch_time(DISPATCH_TIME_NOW, int64_t(second * NSEC_PER_SEC)), dispatch_get_main_queue(),
				^{ !self.superview ? (void)0 : [self isMovingButtons] || count == 4 ? [self drag:from to:to] : [self tapAt:from.x y:from.y]; });
		}
	}
}

- (void)drag:(menu::Finger)from to:(menu::Finger)to
{
	if (![self isMovingButtons])
	{
		[self scrollBy:from.y - to.y];
		return;
	}
	_pages->buttons.FingersDown({from});
	_pages->buttons.FingersMoved({to});
	_pages->buttons.FingersUp({}, false);
	[self renew];
}

- (void)tapAt:(float)x y:(float)y
{
	const menu::Box list = _pages->ListArea();
	if (!_pages->IsAsking() && _pages->HasList() && list.Has(x, y))
	{
		const float down = y - list.top + float(_scroll.contentOffset.y / _layout->unit);
		const int number = ItemAt(_pages->listItems, x - list.left, down);
		if (number >= 0)
		{
			const menu::Item& item = _pages->listItems.all[size_t(number)];
			const float at = x - list.left;
			[self press:true number:number step:!item.step ? 0 : at >= item.higherFrom ? 1 : at < item.lowerUntil ? -1 : 0];
		}
		return;
	}
	const int number = ItemAt([self itemsNow], x, y);
	if (number >= 0)
	{
		[self press:false number:number step:0];
	}
}

@end
