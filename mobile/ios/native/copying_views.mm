#include "copying_views.h"
#include "menu/words.h"
#include <cmath>

namespace
{
	// Places on the picture of the machine's frame, whose corner is not that of the machine.
	constexpr float kLeft = 31, kTop = -18;
	constexpr float kReelLeft = 61, kReelStep = 200, kReelTop = 97, kReelBottom = 453, kReelMiddle = 280, kPictureStep = 120;
	constexpr int kRows = 5; // pictures of a reel that can be seen, the winning one in the middle
	const menu::Box kBar = {82, 474, 609, 550};

	CGRect RectOf(const menu::Box& box)
	{
		return CGRectMake(box.left, box.top, box.Width(), box.Height());
	}

	CGRect Around(float x, float y, float half)
	{
		return CGRectMake(x - half, y - half, 2 * half, 2 * half);
	}

	CGColorRef ColourOf(menu::Colour colour)
	{
		const auto part = [colour](int shift) { return CGFloat(colour >> shift & 0xFF) / 255; };
		return [UIColor colorWithRed:part(16) green:part(8) blue:part(0) alpha:part(24)].CGColor;
	}

	CALayer* PictureLayer(const menu::Parts& parts, const std::string& name)
	{
		CALayer* const layer = [CALayer layer];
		layer.contents = (__bridge id)parts.Find(name).In(menu::kWhite);
		layer.minificationFilter = kCAFilterTrilinear;
		return layer;
	}

	// In its own size, with its corner at this place.
	CALayer* PictureAt(const menu::Parts& parts, const std::string& name, float left, float top)
	{
		CALayer* const layer = PictureLayer(parts, name);
		layer.frame = CGRectMake(left, top, parts.Find(name).Width(), parts.Find(name).Height());
		return layer;
	}

	// From the first colour above to the last below.
	CAGradientLayer* GradientLayer(const CGRect& frame, const std::vector<menu::Colour>& colours, NSArray<NSNumber*>* places)
	{
		CAGradientLayer* const layer = [CAGradientLayer layer];
		NSMutableArray* const all = [NSMutableArray new];
		for (const menu::Colour colour : colours)
		{
			[all addObject:(__bridge id)ColourOf(colour)];
		}
		layer.frame = frame;
		layer.colors = all;
		layer.locations = places;
		return layer;
	}
} // namespace

@implementation SlotMachineView
{
	const menu::Parts* _parts;
	menu::SlotMachine* _machine;
	CALayer* _all; // in the units of the machine's pictures
	CALayer* _pictures[menu::SlotMachine::kReels][kRows];
	int _shown[menu::SlotMachine::kReels][kRows];
	CAGradientLayer *_bar, *_winningBar;
	CALayer *_message, *_coinRoom, *_coin;
	std::string _said;
	CADisplayLink* _clock;
}

- (instancetype)initWithFrame:(CGRect)frame parts:(const menu::Parts*)parts machine:(menu::SlotMachine*)machine
{
	if (!(self = [super initWithFrame:frame]))
	{
		return nil;
	}
	self.userInteractionEnabled = NO;
	_parts = parts;
	_machine = machine;
	_said = "-";
	_all = [CALayer layer];
	const CGFloat scale = frame.size.width / menu::SlotMachine::kWide;
	_all.anchorPoint = CGPointZero;
	_all.transform = CATransform3DTranslate(CATransform3DMakeScale(scale, scale, 1), -kLeft, -kTop, 0);
	[self.layer addSublayer:_all];
	[self addReels];
	[_all addSublayer:PictureAt(*parts, "slot", 0, 0)];
	[_all addSublayer:PictureAt(*parts, "slot_title", 64, -32)];
	_bar = GradientLayer(RectOf(kBar), {0xFF1C93CC, 0xFF1378B4, 0xFF0B3F86}, nil);
	_winningBar = GradientLayer(RectOf(kBar), {0xFFFFC93C, 0xFFB86A00}, nil);
	[_all addSublayer:_bar];
	[_all addSublayer:_winningBar];
	[_all addSublayer:GradientLayer(CGRectMake(kBar.left, kBar.top, kBar.Width(), 26), {0x66FFFFFF, 0x1AFFFFFF}, nil)];
	[_all addSublayer:PictureAt(*parts, "slot_bar", 64, 458)];
	[_all addSublayer:[self textLayer:menu::Say("BONUS CHANCE") x:353 y:33 high:44 room:500]];
	_message = [CALayer layer];
	[_all addSublayer:_message];
	[_all addSublayer:PictureAt(*parts, "slot_slit", 658, 153)];
	_coinRoom = [CALayer layer];
	_coin = PictureLayer(*parts, "coin");
	[_coinRoom addSublayer:_coin];
	[_all addSublayer:_coinRoom];
	return self;
}

- (void)addReels
{
	for (int reel = 0; reel < menu::SlotMachine::kReels; ++reel)
	{
		CALayer* const room = [CALayer layer];
		const float left = kReelLeft + float(reel) * kReelStep - 3;
		room.frame = CGRectMake(left, kReelTop, 186, kReelBottom - kReelTop);
		room.bounds = room.frame; // (what is in it has the places of the whole machine)
		room.backgroundColor = UIColor.whiteColor.CGColor;
		room.masksToBounds = YES;
		for (CALayer* __strong& picture : _pictures[reel])
		{
			picture = [CALayer layer];
			picture.minificationFilter = kCAFilterTrilinear;
			[room addSublayer:picture];
		}
		std::fill(std::begin(_shown[reel]), std::end(_shown[reel]), 0);
		// (darker above and below: the reels are round)
		[room addSublayer:GradientLayer(CGRectMake(left, 100, 186, 350),
							  {0xE0000000, 0x66000000, 0, 0, 0x66000000, 0xE0000000}, @[ @0, @.13, @.29, @.71, @.87, @1 ])];
		[_all addSublayer:room];
	}
}

// A text with its shadow, round x and y; made smaller where it would not fit.
- (CALayer*)textLayer:(const std::string&)text x:(float)x y:(float)y high:(float)high room:(float)room
{
	const menu::Letters& letters = _parts->bold;
	const float wide = letters.Width(text, high);
	if (wide > room)
	{
		high *= room / wide;
	}
	const CGRect frame = CGRectMake(x - room / 2 - 10, y - high, room + 20, 2 * high);
	const CGFloat scale = _all.transform.m11;
	const CGSize size = CGSizeMake(frame.size.width * scale, frame.size.height * scale);
	UIGraphicsImageRenderer* const renderer = [[UIGraphicsImageRenderer alloc] initWithSize:size];
	UIImage* const image = [renderer imageWithActions:^(UIGraphicsImageRendererContext* context) {
		CGContextScaleCTM(context.CGContext, scale, scale);
		CGContextTranslateCTM(context.CGContext, -frame.origin.x, -frame.origin.y);
		menu::Canvas canvas(context.CGContext);
		letters.Draw(canvas, text, x + 2, y + high / 2 + 3, high, menu::Align::kRound, 0xFF06123A);
		letters.Draw(canvas, text, x, y + high / 2, high, menu::Align::kRound, menu::kWhite);
	}];
	CALayer* const layer = [CALayer layer];
	layer.frame = frame;
	layer.contents = (__bridge id)image.CGImage;
	return layer;
}

- (void)didMoveToWindow
{
	[_clock invalidate];
	_clock = nil;
	if (self.window)
	{
		_clock = [CADisplayLink displayLinkWithTarget:self selector:@selector(goOn)];
		[_clock addToRunLoop:NSRunLoop.mainRunLoop forMode:NSRunLoopCommonModes];
	}
}

- (void)goOn
{
	_machine->GoOn();
	const bool isWinning = _machine->IsWinning();
	const double now = CACurrentMediaTime();
	[CATransaction begin];
	[CATransaction setDisableActions:YES];
	for (int reel = 0; reel < menu::SlotMachine::kReels; ++reel)
	{
		[self placeReel:reel half:isWinning ? 70 * (1.06f + .06f * float(std::sin(now * 9))) : 70];
	}
	_bar.hidden = isWinning;
	_winningBar.hidden = !isWinning;
	const std::string says = _machine->Message();
	if (says != _said)
	{
		_said = says;
		CALayer* const message = [self textLayer:says x:351 y:513 high:30 room:480];
		[_all replaceSublayer:_message with:message];
		_message = message;
	}
	[self placeCoin:now];
	[CATransaction commit];
}

// half: of the picture in the middle.
- (void)placeReel:(int)reel half:(float)half
{
	const float position = _machine->Position(reel), middle = std::floor(position);
	for (int row = 0; row < kRows; ++row)
	{
		const float down = float(row - kRows / 2);
		CALayer* const layer = _pictures[reel][row];
		const int picture = menu::SlotMachine::PictureAt(reel, int(middle) + row - kRows / 2);
		if (_shown[reel][row] != picture)
		{
			_shown[reel][row] = picture;
			layer.contents = (__bridge id)_parts->Find("fruit" + std::to_string(picture)).In(menu::kWhite);
		}
		const float y = kReelMiddle + (middle + down - position) * kPictureStep;
		layer.frame = Around(kReelLeft + float(reel) * kReelStep + 90, y, down ? 70 : half);
	}
}

// The coin waits beside the slot, or goes into it.
- (void)placeCoin:(double)now
{
	constexpr float kHalf = 54.5f;
	const bool isFalling = _machine->CoinIn() > 0;
	_coinRoom.hidden = !_machine->HasCoin();
	_coinRoom.frame = isFalling ? CGRectMake(709, 0, 191, 550) : CGRectMake(600, 0, 300, 550);
	_coinRoom.bounds = _coinRoom.frame;
	_coinRoom.masksToBounds = isFalling;
	const float swell = isFalling ? 1 : 1 + .04f * float(std::sin(std::fmod(now * 5, 2 * M_PI)));
	_coin.frame = Around(691 - _machine->CoinIn() * 92 + kHalf, 261, kHalf * swell);
}

@end

// ---- a ring with a diskette that comes and goes, and a star that runs around it

@implementation SavingIconView
{
	CALayer *_star, *_disk;
}

- (instancetype)initWithFrame:(CGRect)frame parts:(const menu::Parts*)parts
{
	if (!(self = [super initWithFrame:frame]))
	{
		return nil;
	}
	self.userInteractionEnabled = NO;
	const CGFloat scale = frame.size.width / 138; // (the ring is the largest)
	const auto add = [&](const char* name, CGFloat high)
	{
		CALayer* const layer = PictureLayer(*parts, name);
		const CGFloat wide = high * parts->Find(name).Width() / parts->Find(name).Height();
		layer.bounds = CGRectMake(0, 0, wide * scale, high * scale);
		layer.position = CGPointMake(frame.size.width / 2, frame.size.height / 2);
		[self.layer addSublayer:layer];
		return layer;
	};
	add("save_back", 130);
	add("save_ring", 138);
	_disk = add("save_disk", 48);
	_star = add("save_star", 115);
	return self;
}

// (animations go when the view leaves its window)
- (void)didMoveToWindow
{
	constexpr double kTurn = 1.333; // seconds
	CABasicAnimation* const turn = [CABasicAnimation animationWithKeyPath:@"transform.rotation.z"];
	turn.fromValue = @0;
	turn.toValue = @(2 * M_PI);
	turn.duration = kTurn;
	turn.repeatCount = HUGE_VALF;
	turn.removedOnCompletion = NO;
	[_star addAnimation:turn forKey:@"turn"];
	CAKeyframeAnimation* const blink = [CAKeyframeAnimation animationWithKeyPath:@"opacity"];
	blink.values = @[ @.6, @.6, @0, @.6 ];
	blink.keyTimes = @[ @0, @.5, @.75, @1 ];
	blink.duration = kTurn;
	blink.repeatCount = HUGE_VALF;
	blink.removedOnCompletion = NO;
	[_disk addAnimation:blink forKey:@"blink"];
}

@end
