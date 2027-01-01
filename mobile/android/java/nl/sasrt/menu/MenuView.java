package nl.sasrt.menu;

import android.content.Context;
import android.graphics.Canvas;
import android.graphics.Color;
import android.view.InputDevice;
import android.view.KeyEvent;
import android.view.MotionEvent;
import android.view.View;
import android.view.WindowInsets;
import java.io.IOException;
import java.util.function.Supplier;
import nl.sasrt.common.DeviceMotor;
import nl.sasrt.common.Words;
import nl.sasrt.files.GameFiles;
import nl.sasrt.mods.Mod;
import nl.sasrt.mods.Mods;
import nl.sasrt.settings.Options;
import nl.sasrt.sound.Sound;

/**
 * The start screen, in the style of the game's own menus: its background, logo, medals, icons and letters, its slanted
 * tabs and glowing edges. This has the page that is shown and the question over it; each page draws itself (MenuPage),
 * and MenuTouch and MenuKeys turn what the player does into presses.
 */
public final class MenuView extends View {
  /** What the pages ask of the app (LauncherActivity). */
  public interface Host {
    void play();

    /** Asks the player whether to do the phone's test. */
    void offerTest();

    void chooseFolder();

    void chooseFile();

    void copyFiles();

    /** Brings the game to an SD card, or back to the device. */
    void changePlace();

    void lookForUpdate();

    void leave();

    void languageChanged();

    /** Plays the music that belongs to the page. */
    void turnMusic();

    /** Lets the player choose another graphics driver. */
    void chooseDriver();

    /** Asks under which name the player races with others. */
    void chooseName();

    /** Asks for a friend's code, and starts the game there. */
    void joinFriend();

    void exportSave();

    void importSave();

    void saveLog();

    Mods mods();

    /** Asks what to look for among the mods. */
    void searchMods();

    /** Tells it when another mod that is on has the same files as this one. */
    void tellRival(Mod mod);

    /** Opens a page in the player's browser. */
    void openPage(String url);
  }

  public enum Page { HOME, SETTINGS, BUTTONS, PADS, TEST, MODS, MOD, FILES, CREDITS }

  /** How long a page or a question takes to come in, in nanoseconds. */
  private static final float ENTRANCE_TIME = 2.2e8f;
  /** How far beside its place a page begins. */
  private static final float ENTRANCE_SHIFT = 46;
  private static final long REST = 800_000_000L;

  final Host host;
  final Options options;
  final DeviceMotor motor;
  final GameFiles files;
  public final MenuStatus status = new MenuStatus();
  final MenuLayout layout = new MenuLayout();
  final MenuItems items = new MenuItems();
  final MenuScroll scroll;
  final MenuPainter painter;
  /** Null as long as the game's pictures aren't there. */
  public final SlotMachine slotMachine;

  private final MenuPage homePage;
  private final SettingsPage settingsPage;
  private final ButtonPage buttonPage;
  private final PadPage padPage;
  private final MenuPage testPage;
  private final MenuPage filesPage;
  private final ModsPage modsPage;
  private final ModPage modPage;
  private final MenuPage copyingPage;
  private final CreditsPage creditsPage;
  private final MenuPage questionPage;
  private final MenuTouch touch;
  final MenuKeys keys;

  private Page page = Page.HOME;
  private Question question; // null when there is none
  private long shownSince; // since when the page or the question is there
  private float entrance;
  private long restsUntil;
  private boolean isKeptAwake;
  private float modsPlace; // how far the list of mods was scrolled when one of them was opened

  public MenuView(Context context, Host host, Options options, GameFiles files) throws IOException {
    super(context);
    this.host = host;
    this.options = options;
    motor = new DeviceMotor(context);
    this.files = files;
    scroll = new MenuScroll(context);
    painter = new MenuPainter(layout, files.art, true);
    slotMachine = painter.isPlain ? null : new SlotMachine(files.art.menu(), painter.bold);
    homePage = new HomePage(this);
    settingsPage = new SettingsPage(this);
    buttonPage = new ButtonPage(this);
    padPage = new PadPage(this);
    testPage = new TestPage(this);
    modsPage = new ModsPage(this);
    modPage = new ModPage(this);
    filesPage = new FilesPage(this);
    copyingPage = new CopyingPage(this);
    creditsPage = new CreditsPage(this);
    questionPage = new QuestionPage(this);
    touch = new MenuTouch(this);
    keys = new MenuKeys(this);
    setFocusable(true);
    setFocusableInTouchMode(true);
    setDefaultFocusHighlightEnabled(false); // with a controller Android lays a white haze over what has the focus
    if (painter.isPlain) {
      page = Page.FILES;
    }
  }

  /** Whether it has the plain look, as the game's own pictures aren't there yet. It shows only the files then. */
  public boolean isPlain() {
    return painter.isPlain;
  }

  // ---- pages

  public Page page() {
    return page;
  }

  public void show(Page wanted) {
    Page next = isPlain() ? Page.FILES : wanted == Page.MOD && !modPage.isOpen() ? Page.MODS : wanted;
    if (next != page) {
      Sound.make(next == Page.HOME ? Sound.PAGE_OFF : Sound.PAGE);
    }
    setPage(next);
    host.turnMusic();
    items.keptHelp = null;
    settingsPage.showGeneral(false);
    padPage.open();
    if (next == Page.BUTTONS) {
      buttonPage.open();
    }
    items.focus = currentPage().mainItem();
    scroll.position = scroll.start;
    scroll.stop();
    creditsPage.restart();
    keepAwake(next == Page.CREDITS);
    shownSince = System.nanoTime();
    invalidate();
  }

  private void setPage(Page next) {
    page = next;
    scroll.start = next == Page.CREDITS ? CreditsPage.START : 0;
  }

  void openMod(Mod mod) {
    float place = scroll.position;
    modPage.open(mod);
    show(Page.MOD);
    modsPlace = place;
  }

  /** Back where the language was changed, now in the new one: a menu in another language is another MenuView. */
  public void showLanguages(boolean withPad) {
    setPage(Page.SETTINGS);
    settingsPage.showGeneral(true);
    items.usesPad = withPad;
    items.focus = settingsPage.languageItem();
    shownSince = 0;
    invalidate();
  }

  /** The settings for racing together. */
  void showOnline() {
    show(Page.SETTINGS);
    settingsPage.showGeneral(true);
    int item = settingsPage.onlineItem();
    items.focus = items.usesPad ? item : settingsPage.mainItem();
    invalidate();
  }

  /** The copying goes on in this screen, which took the place of another. */
  public void showCopying(boolean withPad) {
    setPage(Page.FILES);
    items.usesPad = withPad;
    shownSince = 0;
    invalidate();
  }

  /** Whether going back did something. */
  public boolean goBack() {
    if (question != null) {
      Sound.make(Sound.BACK);
      answer(question.buttons.length - 1);
      return true;
    }
    if (page == Page.HOME || isPlain() || status.copying != null) {
      return status.copying != null || status.looking != null;
    }
    Page from = page;
    Sound.make(Sound.BACK);
    if (items.isInPanel()) {
      items.focus = currentPage().mainItem();
      invalidate();
      return true;
    }
    if (from == Page.PADS && padPage.stopWaiting()) {
      return true;
    }
    if (from == Page.PADS && items.usesPad && items.focused().step != null) {
      items.focus = padPage.mainItem(); // from the slider, where left and right change it, to the list
      invalidate();
      return true;
    }
    if (from == Page.PADS || from == Page.BUTTONS) {
      show(Page.SETTINGS);
      settingsPage.showGeneral(true);
      items.focus = settingsPage.itemOf(from);
      return true;
    }
    if (from == Page.MOD) {
      if (modPage.closePicture()) {
        return true;
      }
      show(Page.MODS);
      scroll.position = modsPlace;
      items.focus = modsPage.openedItem();
      return true;
    }
    show(from == Page.TEST ? Page.SETTINGS : Page.HOME);
    if (page == Page.HOME) {
      items.focus = homeItemOf(from);
    }
    return true;
  }

  /** The main menu's item that leads to a page. */
  private static int homeItemOf(Page page) {
    switch (page) {
      case CREDITS:
        return 4; // (after the tabs)
      case FILES:
        return 3;
      case MODS:
        return 2;
      default:
        return 1;
    }
  }

  // ---- questions

  /** Asks something over the page. The last button is also what going back means; those without an action close it. */
  public Question ask(String title, String text, String[] buttons, Runnable... actions) {
    Sound.make(Sound.QUESTION);
    question = new Question(title, text, buttons, actions);
    items.focus = 0;
    shownSince = System.nanoTime();
    invalidate();
    return question;
  }

  /** Lets the player type something over the page: Typing has the keyboard. */
  public void askToType(
      String title, Supplier<String> typed, Runnable typeOn, String[] buttons, Runnable... actions) {
    Question asked = ask(title, "", buttons, actions);
    asked.typed = typed;
    asked.typeOn = typeOn;
  }

  /** A text of somebody else, for in a question. */
  public String known(String text) {
    return painter.din.known(text);
  }

  /** The question that is there, or null. */
  public Question question() {
    return question;
  }

  public boolean isAsking() {
    return question != null;
  }

  /** Takes a question away that needs no answer any more, if it is still there. */
  public void close(Question old) {
    if (question == old) {
      question = null;
      items.focus = currentPage().mainItem();
      invalidate();
    }
  }

  /** Does what one of the question's buttons does. */
  public void answer(int button) {
    Sound.make(Sound.QUESTION_OFF);
    Question answered = question;
    question = null;
    items.focus = currentPage().mainItem();
    invalidate();
    answered.doAnswer(button);
  }

  // ---- presses

  public boolean usesPad() {
    return items.usesPad;
  }

  /** Takes no presses for a moment: those were still for the slot machine. */
  public void rest() {
    restsUntil = System.nanoTime() + REST;
    items.pressed = null;
  }

  boolean isResting() {
    return System.nanoTime() < restsUntil;
  }

  @Override
  public boolean onTouchEvent(MotionEvent event) {
    if (layout.unit != 0) {
      if (page == Page.BUTTONS && question == null) {
        buttonPage.onTouch(event);
      } else {
        touch.onTouch(event);
      }
      invalidate();
    }
    return true;
  }

  /** What a controller does is first for the page on which its buttons are chosen. */
  private boolean isForPads() {
    return page == Page.PADS && question == null;
  }

  @Override
  public boolean dispatchKeyEvent(KeyEvent event) {
    return isForPads() && padPage.onKey(event) || super.dispatchKeyEvent(event);
  }

  @Override
  public boolean onGenericMotionEvent(MotionEvent event) {
    boolean isPad = (event.getSource() & InputDevice.SOURCE_JOYSTICK) == InputDevice.SOURCE_JOYSTICK;
    if (isPad && page == Page.MOD) {
      keys.scrollWithStick(event);
    }
    return isPad && isForPads() && padPage.onMotion(event) || super.onGenericMotionEvent(event);
  }

  @Override
  public boolean onKeyDown(int code, KeyEvent event) {
    return keys.onKeyDown(code, event) || super.onKeyDown(code, event);
  }

  // ---- drawing

  /** Lets a press be felt, as strong as the player has chosen. */
  void tick() {
    motor.tick(options.touchShake());
  }

  /** Whether the screen has to stay on. */
  void keepAwake(boolean on) {
    if (isKeptAwake != on) {
      isKeptAwake = on;
      post(() -> setKeepScreenOn(on));
    }
  }

  /** How far the page or the question has come in, from 0 to 1. */
  float entrance() {
    return entrance;
  }

  @Override
  protected void onSizeChanged(int width, int height, int oldWidth, int oldHeight) {
    layout.resize(width, height);
  }

  @Override
  protected void onDraw(Canvas canvas) {
    if (layout.unit == 0) {
      return;
    }
    WindowInsets insets = getRootWindowInsets();
    layout.keepClearOf(insets == null ? null : insets.getDisplayCutout());
    if (scroll.goOn()) {
      postInvalidateOnAnimation();
    }
    float time = Math.min(1, (System.nanoTime() - shownSince) / ENTRANCE_TIME);
    entrance = 1 - (1 - time) * (1 - time) * (1 - time);
    if (time < 1) {
      postInvalidateOnAnimation();
    }
    canvas.save();
    layout.applyTo(canvas);
    painter.drawBackground(canvas);
    items.startPicture();
    drawPage(canvas);
    if (question != null) {
      items.coverAll();
      questionPage.draw(canvas);
    } else if (page != Page.BUTTONS && !(page == Page.MOD && modPage.isLarge())) { // (they have the whole screen)
      drawBottom(canvas);
    }
    items.keepFocusOnAnItem();
    canvas.restore();
  }

  private void drawPage(Canvas canvas) {
    canvas.save();
    if (question == null) {
      canvas.translate((1 - entrance) * ENTRANCE_SHIFT, 0);
    }
    currentPage().draw(canvas);
    canvas.restore();
  }

  private MenuPage currentPage() {
    switch (page) {
      case HOME:
        return homePage;
      case SETTINGS:
        return settingsPage;
      case BUTTONS:
        return buttonPage;
      case PADS:
        return padPage;
      case TEST:
        return testPage;
      case MODS:
        return modsPage;
      case MOD:
        return modPage;
      case CREDITS:
        return creditsPage;
      default:
        return status.copying != null ? copyingPage : filesPage;
    }
  }

  /** The line at the bottom with what the chosen thing does, and the round button back. */
  private void drawBottom(Canvas canvas) {
    float left = layout.left + 6;
    if (page != Page.HOME && status.copying == null && !isPlain()) {
      MenuItem item = items.add(layout.left - 14, 634, layout.left + 66, 714, Words.say("Back"), this::goBack);
      item.sound = null; // goBack makes it
      boolean isLit = items.isDown(item) || items.isAimed(item);
      painter.parts.backButton(canvas, layout.left + 26, 673, 35, isLit);
      left = layout.left + 84;
    }
    if (page == Page.CREDITS) {
      return;
    }
    painter.drawLine(canvas, left, layout.right, 646, 0x99a9c3ee);
    painter.drawFitted(canvas, painter.din, help(), left, 676, 17, layout.right - left, Letters.FROM_X, Color.WHITE);
  }

  private String help() {
    if (items.keptHelp != null && !items.usesPad) {
      return items.keptHelp;
    }
    if (items.pressed != null) {
      return items.pressed.help;
    }
    if (items.focus >= items.count()) {
      return "";
    }
    return items.get(items.usesPad ? items.focus : currentPage().mainItem()).help;
  }
}
