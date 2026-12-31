package nl.sasrt.menu;

import android.graphics.Bitmap;
import android.graphics.Canvas;
import android.graphics.Color;
import android.graphics.ColorMatrix;
import android.graphics.ColorMatrixColorFilter;
import android.graphics.Paint;
import android.graphics.RectF;
import android.view.InputDevice;
import android.view.KeyEvent;
import android.view.MotionEvent;
import java.util.Locale;
import nl.sasrt.common.PadMotors;
import nl.sasrt.common.PadState;
import nl.sasrt.settings.Options;
import nl.sasrt.settings.PadChoice;
import nl.sasrt.sound.Sound;

/** Which buttons of a controller do what: the player presses one on the controller itself. */
final class PadPage extends MenuPage {
  private static final float TOP = 122;
  private static final float BOTTOM = 624;
  private static final float ROW_HEIGHT = 48;
  private static final float ROW_STEP = 56;
  private static final float KNOB = 38; // half of the slider's knob
  private static final int NONE = -1;

  // the pictures of the controller, and where its buttons are on them: x, y and how large, in the pictures' own points
  private static final float FRONT_AT = 274;
  private static final float TOP_AT = 436;
  private static final float PICTURE_SCALE = .72f;
  private static final float STICK_WAY = 24; // from a stick's middle, and the D-pad's
  private static final float[][] FRONT = {{136, 146, 37}, {136, 146, 37}, {136, 146, 37}, {136, 146, 37}, {242, 78, 12},
      {155, 78, 12}, {78, 74, 30}, {256, 146, 30}, null, null, null, null, {316, 109, 15}, {348, 77, 15}, {285, 76, 15},
      {316, 45, 15}, null, null, {78, 74, 30}, {78, 74, 30}, {78, 74, 30}, {78, 74, 30}, {256, 146, 30}, {256, 146, 30},
      {256, 146, 30}, {256, 146, 30}};
  private static final float[] LEFT_BUMPER = {55, 77, 24};
  private static final float[] RIGHT_BUMPER = {303, 77, 24};
  private static final float[] LEFT_TRIGGER = {68, 30, 24};
  private static final float[] RIGHT_TRIGGER = {295, 30, 24};

  private final Paint grey = new Paint(); // for what can't be used
  private final Paint ring = new Paint(Paint.ANTI_ALIAS_FLAG);
  private final RectF edged = new RectF();
  private PadState state = new PadState();
  private int device = NONE;
  private PadChoice choice; // null without a controller
  /** The action that waits for a button. */
  private int waiting = NONE;
  /** What was held when it began to wait: those don't count until they have been let go. */
  private boolean[] before;
  /** The action whose button is lit on the picture. */
  private int shown = NONE;

  PadPage(MenuView menu) {
    super(menu);
    ring.setStyle(Paint.Style.STROKE);
    ColorMatrix noColour = new ColorMatrix();
    noColour.setSaturation(0);
    grey.setColorFilter(new ColorMatrixColorFilter(noColour));
    grey.setAlpha(140);
  }

  void open() {
    waiting = NONE;
  }

  /** Whether there was something to stop. */
  boolean stopWaiting() {
    boolean wasWaiting = waiting != NONE;
    waiting = NONE;
    return wasWaiting;
  }

  // ---- the controller

  private static boolean isPad(InputDevice pad) {
    return pad != null && !pad.isVirtual() && pad.supportsSource(InputDevice.SOURCE_GAMEPAD);
  }

  /** The one that was used last, else the first that is there. */
  private void findPad() {
    if (isPad(InputDevice.getDevice(device))) {
      return;
    }
    device = NONE;
    choice = null;
    waiting = NONE;
    for (int number : InputDevice.getDeviceIds()) {
      if (isPad(InputDevice.getDevice(number))) {
        use(number);
        return;
      }
    }
  }

  private void use(int number) {
    if (number != device) {
      device = number;
      state = new PadState();
      choice = new PadChoice(menu.getContext(), InputDevice.getDevice(number));
      waiting = NONE;
    }
  }

  /** Whether it was meant for this page, and not for going through it. */
  boolean onKey(KeyEvent event) {
    if (!PadState.isButton(event) || !isPad(event.getDevice())) {
      return false;
    }
    use(event.getDeviceId());
    state.onKey(event);
    menu.invalidate();
    return take();
  }

  boolean onMotion(MotionEvent event) {
    if (!isPad(event.getDevice())) {
      return false;
    }
    use(event.getDeviceId());
    state.onMotion(event);
    menu.invalidate();
    return take();
  }

  private boolean take() {
    if (waiting == NONE) {
      return false;
    }
    int button = PadChoice.newlyPressed(before, state);
    boolean[] now = PadChoice.pressed(state);
    for (int i = 0; i < before.length; i++) {
      before[i] &= now[i];
    }
    if (button >= 0) {
      choice.choose(waiting, button);
      waiting = NONE;
      Sound.make(Sound.SELECT);
      menu.invalidate();
    }
    return true;
  }

  // ---- drawing

  @Override
  void draw(Canvas canvas) {
    findPad();
    painter.drawHeading(canvas, say("CONTROLLER"),
        say(choice == null ? "Choose which button does what" : "Choose an action, then press the button that you want for it"));
    float middle = layout.left + 400;
    painter.drawPanel(canvas, middle + 22, TOP, layout.right, BOTTOM, say("IN A RACE"));
    shown = waiting;
    if (choice == null) {
      menu.scroll.end = 0;
      painter.setTextColour(MenuPainter.SOFT);
      painter.wrap(canvas, say("Connect a controller to choose its buttons."), (middle + 22 + layout.right) / 2, 360,
          layout.right - middle - 120, 19, 32, Letters.ROUND_X);
      postLook();
    } else {
      drawList(canvas, middle + 22);
    }
    drawController(canvas, layout.left, middle);
  }

  /** One that is connected while this page is open shows up by itself. */
  private void postLook() {
    menu.postInvalidateDelayed(500);
  }

  private void drawController(Canvas canvas, float left, float right) {
    painter.drawPanel(canvas, left, TOP, right, BOTTOM, choice == null ? say("CONTROLLER") : choice.name);
    float middle = (left + right) / 2;
    Pictures pictures = painter.pictures;
    int alpha = choice == null ? 120 : 255;
    painter.drawPicture(canvas, pictures.padFront, middle, FRONT_AT, pictures.padFront.getHeight() * PICTURE_SCALE, alpha);
    painter.drawPicture(canvas, pictures.padTop, middle, TOP_AT, pictures.padTop.getHeight() * PICTURE_SCALE, alpha);
    if (choice == null) {
      return;
    }
    boolean[] pressed = PadChoice.pressed(state);
    for (int i = 0; i < pressed.length; i++) {
      if (pressed[i]) {
        drawMark(canvas, middle, i, 0xffffd24a);
      }
    }
    if (shown != NONE) {
      drawMark(canvas, middle, choice.button(shown), 0xff46d7ff);
    }
    InputDevice pad = InputDevice.getDevice(device);
    boolean canShake = pad != null && PadMotors.count(pad) > 0;
    // what goes for a controller that can't is grey, and says why
    String why = say("Android can't make this controller vibrate. Try connecting it with a cable.");
    Runnable tellWhy = () -> menu.ask(say("NO VIBRATION"), why, new String[] {say("OK")});
    if (!canShake) {
      canvas.saveLayer(left + 8, 500, right - 8, 550, grey);
    }
    drawStrength(canvas, left + 18, 506, right - 18, 546, canShake, canShake ? null : why, tellWhy);
    if (!canShake) {
      canvas.restore();
    }
    button(canvas, left + 18, 552, middle - 6, 606, say("RESET TO DEFAULT"), false,
        say("All buttons of this controller as the game has them"), () -> {
          choice.restore();
          menu.invalidate();
        });
    if (canShake) {
      button(canvas, middle + 6, 552, right - 18, 606, say("TEST VIBRATION"), false,
          say("Shakes the controller for a moment"), () -> PadMotors.tryOut(pad, menu.options.shakeStrength()));
      return;
    }
    canvas.saveLayer(middle, 544, right - 10, 614, grey);
    button(canvas, middle + 6, 552, right - 18, 606, say("TEST VIBRATION"), false, why,
        tellWhy);
    canvas.restore();
  }

  /** How strongly it shakes, with the game's own slider. */
  private void drawStrength(Canvas canvas, float left, float top, float right, float bottom, boolean canShake, String why,
      Runnable tellWhy) {
    int percent = menu.options.shakeStrength();
    float y = (top + bottom) / 2;
    float lineFrom = left + 126;
    float knob = lineFrom + KNOB + (right - lineFrom - 2 * KNOB) * percent / Options.MOST_SHAKE;
    String help = canShake ? say("How strongly your controller vibrates. 100% is the same as on PC.") : why;
    MenuItem item = items.add(left, top, right, bottom, help, canShake ? null : tellWhy);
    if (canShake) {
      addSlider(item, lineFrom + KNOB, right - KNOB);
    }
    if (items.isAimed(item)) {
      painter.drawEdge(canvas, item.area);
    }
    painter.drawFitted(canvas, painter.bold, say("VIBRATION"), left + 4, y + 5.5f, 15.5f, 112, Letters.FROM_X, Color.WHITE);
    painter.parts.slider(canvas, lineFrom, right, y, 1.1f, (knob - lineFrom) / (right - lineFrom));
    painter.parts.knob(canvas, knob, y, 1.1f);
    painter.drawBold(canvas, percent == 0 ? say("Off") : percent + "%", knob, y + 5.5f, 15.5f, Letters.ROUND_X);
  }

  private void addSlider(MenuItem item, float from, float to) {
    Options options = menu.options;
    item.slideFrom = from;
    item.slideTo = to;
    item.slide = part -> setStrength((int) Math.round(part * Options.MOST_SHAKE / Options.SHAKE_STEP) * Options.SHAKE_STEP);
    item.slid = () -> PadMotors.tryOut(options.shakeStrength());
    item.higherFrom = Float.MAX_VALUE; // (no arrows: only a controller goes by steps)
    item.step = way -> {
      if (setStrength(options.shakeStrength() + way * Options.SHAKE_STEP)) {
        PadMotors.tryOut(options.shakeStrength());
      }
    };
  }

  /** Whether that changed it. */
  private boolean setStrength(int percent) {
    int wanted = Math.max(0, Math.min(Options.MOST_SHAKE, percent));
    if (wanted == menu.options.shakeStrength()) {
      return false;
    }
    menu.options.setShakeStrength(wanted);
    menu.tick();
    menu.invalidate();
    return true;
  }

  /** A ring round a button; of a stick or the D-pad also which way. */
  private void drawMark(Canvas canvas, float middle, int button, int colour) {
    boolean isFront = FRONT[button] != null;
    float[] place = isFront ? FRONT[button] : placeOnTop(button);
    if (place == null) {
      return;
    }
    Bitmap picture = isFront ? painter.pictures.padFront : painter.pictures.padTop;
    float x = middle + (place[0] - picture.getWidth() / 2f) * PICTURE_SCALE;
    float y = (isFront ? FRONT_AT : TOP_AT) + (place[1] - picture.getHeight() / 2f) * PICTURE_SCALE;
    drawRing(canvas, x, y, place[2] * PICTURE_SCALE + 3, colour);
    int across = PadChoice.across(button);
    int down = PadChoice.down(button);
    if (across != 0 || down != 0) {
      ring.setStyle(Paint.Style.FILL);
      canvas.drawCircle(x + across * STICK_WAY * PICTURE_SCALE, y + down * STICK_WAY * PICTURE_SCALE, 7, ring);
      ring.setStyle(Paint.Style.STROKE);
    }
  }

  private static float[] placeOnTop(int button) {
    switch (button) {
      case PadChoice.LEFT_BUMPER:
        return LEFT_BUMPER;
      case PadChoice.RIGHT_BUMPER:
        return RIGHT_BUMPER;
      case PadChoice.LEFT_TRIGGER:
        return LEFT_TRIGGER;
      case PadChoice.RIGHT_TRIGGER:
        return RIGHT_TRIGGER;
      default:
        return null;
    }
  }

  private void drawRing(Canvas canvas, float x, float y, float radius, int colour) {
    ring.setColor(colour & 0x60ffffff);
    ring.setStrokeWidth(11);
    canvas.drawCircle(x, y, radius, ring);
    ring.setColor(colour);
    ring.setStrokeWidth(4);
    canvas.drawCircle(x, y, radius, ring);
  }

  private void drawList(Canvas canvas, float panelLeft) {
    MenuScroll scroll = menu.scroll;
    RectF list = scroll.list;
    list.set(panelLeft + 4, 174, layout.right - 4, 620);
    scroll.end = Math.max(0, PadChoice.ACTIONS * ROW_STEP + 12 - list.height());
    scroll.moveTo(scroll.position);
    float left = panelLeft + 18;
    float right = layout.right - 40;
    float top = list.top + 10 - scroll.position;
    edged.setEmpty();
    canvas.save();
    canvas.clipRect(list);
    for (int i = 0; i < PadChoice.ACTIONS; i++) {
      drawRow(canvas, i, left, top, right, top + ROW_HEIGHT);
      top += ROW_STEP;
    }
    if (!edged.isEmpty()) {
      painter.drawEdge(canvas, edged);
    }
    canvas.restore();
    painter.parts.scrollBar(
        canvas, layout.right - 36, list.top + 2, (list.height() - 8) / 451, scroll.position / scroll.end);
  }

  private void drawRow(Canvas canvas, int action, float left, float top, float right, float bottom) {
    boolean isWaiting = waiting == action;
    MenuItem item = items.add(left, top, right, bottom, say("Then press the button on your controller. If it already did something, the two trade places."), () -> {
      waiting = isWaiting ? NONE : action;
      before = PadChoice.pressed(state);
      menu.invalidate();
    });
    item.isInList = true;
    if (bottom < menu.scroll.list.top || top > menu.scroll.list.bottom) {
      return;
    }
    float middle = left + (right - left) * .5f;
    float y = (top + bottom) / 2;
    painter.drawButton(canvas, item.area, isWaiting, items.isDown(item));
    if (isWaiting || items.isAimed(item)) {
      edged.set(item.area);
      shown = waiting == NONE ? action : waiting;
    }
    painter.drawFitted(canvas, painter.bold, PadChoice.actionName(action).toUpperCase(Locale.ROOT), left + 20, y + 5.5f,
        15.5f, middle - left - 56, Letters.FROM_X, Color.WHITE);
    if (choice.isChanged(action)) {
      painter.drawPicture(canvas, painter.pictures.star, middle - 20, y, 20, 255);
    }
    painter.parts.value(canvas, middle, top + 6, right - 12, bottom - 6);
    float valueAt = (middle + right - 12) / 2;
    Bitmap picture = painter.pictures.padButtons.get(choice.buttonPicture(action));
    if (picture != null && !isWaiting) {
      painter.drawPicture(canvas, picture, valueAt, y, picture.getHeight() * .95f, 255);
      return;
    }
    painter.drawFitted(canvas, painter.din, isWaiting ? say("Press a button") : choice.buttonName(action), valueAt, y + 6,
        17, right - middle - 40, Letters.ROUND_X, Color.WHITE);
  }
}
