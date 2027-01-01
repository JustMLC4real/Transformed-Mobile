package nl.sasrt;

import android.app.Activity;
import android.app.AlertDialog;
import android.content.ActivityNotFoundException;
import android.content.Intent;
import android.content.IntentFilter;
import android.content.res.Configuration;
import android.net.Uri;
import android.os.BatteryManager;
import android.os.Build;
import android.os.Bundle;
import android.os.Handler;
import android.os.Looper;
import android.os.PowerManager;
import android.provider.DocumentsContract;
import android.text.InputType;
import android.view.WindowManager;
import android.view.inputmethod.EditorInfo;
import android.widget.EditText;
import android.widget.FrameLayout;
import android.widget.Toast;
import android.window.OnBackInvokedDispatcher;
import java.io.IOException;
import java.util.Locale;
import java.util.function.Consumer;
import nl.sasrt.chip.ChipTest;
import nl.sasrt.common.Lying;
import nl.sasrt.common.SystemBars;
import nl.sasrt.common.Words;
import nl.sasrt.files.GameFiles;
import nl.sasrt.game.GameActivity;
import nl.sasrt.install.Release;
import nl.sasrt.install.Updater;
import nl.sasrt.menu.HomePage;
import nl.sasrt.menu.MenuView;
import nl.sasrt.menu.Question;
import nl.sasrt.mods.Mod;
import nl.sasrt.mods.Mods;
import nl.sasrt.settings.DeviceTest;
import nl.sasrt.settings.Online;
import nl.sasrt.settings.Options;

/**
 * The app's start, with the start screen (MenuView). It brings together what that screen can do: choosing and copying
 * the player's files (FileIntake), the icon of the player's iOS version (IconTaker), the start of the game
 * (GameStarter) and the phone's test, the progress and the log as a file (SaveTransfer, LogTransfer), and new versions
 * (UpdateOffer). What the player can do with a log is in ProblemReport.
 */
public class LauncherActivity extends Activity implements MenuView.Host {
  // What another app or Android's settings were opened for.
  static final int CHOOSE_FOLDER = 1;
  static final int CHOOSE_FILE = 2;
  static final int ALLOW_INSTALLING = 3;
  static final int EXPORT_SAVE = 4;
  static final int IMPORT_SAVE = 5;
  static final int SAVE_LOG = 6;
  static final int CHOOSE_DRIVER = 7;

  /** Where Android's own screen for choosing files opens. */
  private static final Uri DOWNLOADS =
      DocumentsContract.buildDocumentUri("com.android.externalstorage.documents", "primary:Download");

  /** From here on phones begin to slow down: 42 degrees, in tenths. */
  private static final int HOT_BATTERY = 420;

  /** Frames a second: with fewer the player is told so. */
  private static final int SMOOTH = 30;

  /** The test's race: one of the heaviest tracks, always the same. */
  private static final String TEST_RACE = "SART_AUTORACE=2,1 SART_AUTOHUD=1 SART_SEED=5 SART_SKIPINTRO=1 "
      + "SART_FRAMECAP=0 SASRT_FULLHZ=1 SASRT_SOUND=mute"; // (nothing that lets the chips slow down)
  private static final String IS_TESTING = "testing"; // (in the saved state)

  final Handler later = new Handler(Looper.getMainLooper());
  private final GameStarter gameStarter = new GameStarter(this);
  private final MenuMusic music = new MenuMusic(this);
  private final InstallPermission installPermission = new InstallPermission(this);
  private final FileIntake fileIntake = new FileIntake(this);
  private final SaveTransfer saveTransfer = new SaveTransfer(this, gameStarter);
  private final UpdateOffer updateOffer = new UpdateOffer(this, installPermission);
  private final LogTransfer logTransfer = new LogTransfer(this, new ProblemReport(this, updateOffer));

  private DriverChoice driverChoice;
  private ChipTest chipTest;
  private PictureSearch pictureSearch;
  private TroubleOffer troubleOffer;
  /** The app is opened, and not made again behind the game. */
  private boolean isOpened;
  private boolean hasBegun;
  private Options options;
  private GameFiles files;
  private MenuView menu;
  private String menuMadeFor; // its language and screen
  private Mods mods;
  private Release update; // a newer version of the app, or null
  private boolean isInFront;
  private boolean isGameGone; // with its SD card
  private boolean isTesting;

  // ---- for the classes around this one

  MenuView menu() {
    return menu;
  }

  GameFiles files() {
    return files;
  }

  MenuMusic music() {
    return music;
  }

  void keepScreenOn(boolean on) {
    if (on) {
      getWindow().addFlags(WindowManager.LayoutParams.FLAG_KEEP_SCREEN_ON);
    } else {
      getWindow().clearFlags(WindowManager.LayoutParams.FLAG_KEEP_SCREEN_ON);
    }
  }

  /** Says something over whatever is on the screen, also over Android's own questions. */
  void showOverAll(String text) {
    Toast.makeText(getApplicationContext(), text, Toast.LENGTH_LONG).show();
  }

  void tell(String title, String text) {
    if (!isDestroyed()) {
      menu.ask(title, text, new String[] {say("OK")});
    }
  }

  /** Opens Android's own screen to choose a file or folder; the music goes on meanwhile. */
  void openChooser(Intent chooser, int request) {
    music.keepOnWhileChoosing();
    startActivityForResult(chooser.putExtra(DocumentsContract.EXTRA_INITIAL_URI, DOWNLOADS), request);
  }

  static Intent anyFile() {
    return new Intent(Intent.ACTION_OPEN_DOCUMENT).addCategory(Intent.CATEGORY_OPENABLE).setType("*/*");
  }

  private static String say(String english, Object... with) {
    return Words.say(english, with);
  }

  // ---- coming and going

  @Override
  protected void onCreate(Bundle state) {
    super.onCreate(state);
    Lying.ask(this);
    HomePage.repeatEntrance();
    driverChoice = new DriverChoice(this);
    chipTest = new ChipTest(this);
    pictureSearch = new PictureSearch(this, chipTest, state);
    troubleOffer = new TroubleOffer(this, logTransfer);
    lookForFiles();
    if (Build.VERSION.SDK_INT >= 33) {
      getOnBackInvokedDispatcher().registerOnBackInvokedCallback(
          OnBackInvokedDispatcher.PRIORITY_DEFAULT, this::goBack);
    }
    SystemBars.hide(getWindow());
    if (state != null) {
      isTesting = state.getBoolean(IS_TESTING);
    }
    isOpened = state == null;
    begin();
  }

  /** What the app does by itself at its start: at once, or as soon as there is a graphics driver that can run the game. */
  void begin() {
    if (driverChoice.isOwnTooOld() || hasBegun) {
      return;
    }
    hasBegun = true;
    chipTest.prepare(() -> driverChoice.tellFailure());
    boolean hasFoundIos = files.findIos();
    if (files.isReady() && !hasFoundIos) {
      takeIconOr(this::offerFirstTest);
    } else {
      menu.show(MenuView.Page.FILES);
      if (files.isComplete()) {
        copyFiles(); // (also after an update that makes some of it anew, out of what is here)
      }
    }
    lookQuietlyForUpdate();
  }

  /** Also when it is behind this screen, or on its way. */
  boolean isGameRunning() {
    return gameStarter.isRunning();
  }

  /** Tells nothing when there is none. */
  private void lookQuietlyForUpdate() {
    Updater.look(getApplicationContext(), found -> later.post(() -> {
      setUpdate(found);
      if (isOpened) {
        updateOffer.offerOnceFree(found);
      }
    }), none -> {});
  }

  void setUpdate(Release found) {
    update = found;
    menu.status.update = found;
    menu.invalidate();
  }

  /**
   * At each start with the game's files there, and once they are copied. Otherwise: how it goes on when the app has the
   * icon already (IconTaker).
   */
  void takeIconOr(Runnable otherwise) {
    new IconTaker(this, installPermission, files.art.hasIos()).takeOr(otherwise);
  }

  /** Sees what there is of the game, and where, and makes the start screen for that. */
  void lookForFiles() {
    files = new GameFiles(this);
    isGameGone = files.place.isGone();
    makeMenu();
  }

  /** Makes the start screen, in the chosen language. */
  void makeMenu() {
    Options.chooseWords(this);
    options = new Options(this, Lying.screen(this));
    menuMadeFor = languageAndScreen();
    try {
      menu = new MenuView(this, this, options, files);
    } catch (IOException e) {
      throw new RuntimeException(e);
    }
    menu.status.update = update;
    FrameLayout frame = new FrameLayout(this);
    frame.addView(menu);
    setContentView(frame);
    chipTest.setFrame(frame);
    menu.requestFocus();
  }

  private String languageAndScreen() {
    return Locale.getDefault() + Lying.size(this);
  }

  @Override
  public void languageChanged() {
    boolean usesPad = menu.usesPad();
    makeMenu();
    menu.showLanguages(usesPad);
  }

  /** The phone's language may be another one now, or the screen: one that was folded open, for instance. */
  @Override
  public void onConfigurationChanged(Configuration configuration) {
    super.onConfigurationChanged(configuration);
    Lying.ask(this);
    if (menuMadeFor.equals(languageAndScreen())) {
      return; // (only turned)
    }
    if (menu.status.copying != null || menu.status.looking != null || menu.isAsking()) {
      return;
    }
    MenuView.Page page = menu.page();
    makeMenu();
    menu.show(page);
  }

  @Override
  protected void onSaveInstanceState(Bundle state) {
    super.onSaveInstanceState(state);
    state.putBoolean(IS_TESTING, isTesting);
    pictureSearch.save(state);
  }

  @Override
  public void onWindowFocusChanged(boolean hasFocus) {
    super.onWindowFocusChanged(hasFocus);
    if (hasFocus) {
      SystemBars.hide(getWindow());
    }
  }

  /** Whether the player is at the start screen itself, with nothing asked and no game on its way. */
  boolean isAtRest() {
    return isInFront && menu.page() == MenuView.Page.HOME && !menu.isAsking() && !gameStarter.isStarting();
  }

  private void goBack() {
    if (!menu.goBack()) {
      finish();
    }
  }

  @Override
  public void onBackPressed() {
    goBack();
  }

  @Override
  public void leave() {
    finish();
  }

  @Override
  protected void onPause() {
    super.onPause();
    isInFront = false;
    music.onPause();
  }

  @Override
  protected void onResume() {
    super.onResume();
    isInFront = true;
    if (isGameGone != files.place.isGone() && menu.status.copying == null) { // the card went or came meanwhile
      lookForFiles();
      menu.show(files.isReady() ? MenuView.Page.HOME : MenuView.Page.FILES);
    }
    if (isTesting && !gameStarter.isStarting()) {
      isTesting = false;
      troubleOffer.take(); // (the test tells itself what went wrong in it)
      if (!pictureSearch.goesOn(options)) {
        showTestResult();
      }
    }
    if (driverChoice.tellFailure()) {
      troubleOffer.take();
    }
    troubleOffer.offerSoon();
    music.onResume(); // (after that, as the test's page has music of its own)
    menu.invalidate();
  }

  @Override
  public void turnMusic() {
    music.turn();
  }

  @Override
  protected void onActivityResult(int request, int result, Intent data) {
    super.onActivityResult(request, result, data);
    if (request == ALLOW_INSTALLING) {
      installPermission.onAnswer();
      return;
    }
    Uri chosen = result == RESULT_OK && data != null ? data.getData() : null;
    if (chosen == null) {
      return;
    }
    if (request == CHOOSE_DRIVER) {
      driverChoice.take(chosen);
    } else if (request == EXPORT_SAVE) {
      saveTransfer.exportTo(chosen);
    } else if (request == IMPORT_SAVE) {
      saveTransfer.importFrom(chosen);
    } else if (request == SAVE_LOG) {
      logTransfer.saveTo(chosen);
    } else {
      fileIntake.look(chosen, request == CHOOSE_FOLDER);
    }
  }

  // ---- the game and the phone's test

  @Override
  public void play() {
    play("");
  }

  /** more: settings for this start alone, with a space before each. */
  private void play(String more) {
    if (driverChoice.tellFailure() || driverChoice.isOwnTooOld()) {
      return;
    }
    if (files.isReady()) {
      isTesting = false;
      startOnceChipIsKnown(options.environment(options.chosenLevel()) + mods().library.environment() + more);
    } else {
      menu.show(MenuView.Page.FILES);
    }
  }

  /** Starts the game with these settings, and with the ways around what the graphics chip gets wrong. */
  private void startOnceChipIsKnown(String settings) {
    Question waiting = chipTest.isNeeded()
        ? menu.ask(say("ONE MOMENT"), say("Your graphics chip is being tested. The game starts by itself after that."),
              new String[] {say("BACK")}, chipTest::forget)
        : null;
    chipTest.prepare(() -> {
      menu.close(waiting);
      if (driverChoice.tellFailure()) { // (nothing of it came on the screen in the test)
        isTesting = false;
        return;
      }
      gameStarter.start(settings + " " + chipTest.environment());
    });
  }

  /** Once, at the first start with the game's files there. */
  void offerFirstTest() {
    if (options.wasTestOffered() || options.test() != null) {
      return;
    }
    options.setTestOffered();
    menu.ask(say("WHICH LEVEL FITS?"),
        say("Let your device drive a race for about two minutes. After that you see which level fits it. You can also do this later, at Settings."),
        new String[] {say("START TEST"), say("LATER")}, this::checkBeforeTest);
  }

  @Override
  public void offerTest() {
    if (!files.isReady()) {
      menu.show(MenuView.Page.FILES);
      return;
    }
    menu.ask(say("DEVICE TEST"),
        say("The device now drives by itself for about two minutes. Leave it alone for a moment. You can stop it with the button at the top right, or with Back."),
        new String[] {say("START"), say("BACK")}, this::checkBeforeTest);
  }

  /**
   * A device that holds itself back would get a level that is too low; the player may go on all the same. Not every
   * device tells Android when it is hot, but all of them tell how warm the battery is.
   */
  private void checkBeforeTest() {
    PowerManager power = getSystemService(PowerManager.class);
    if (power.isPowerSaveMode()) {
      askBeforeTest(say("BATTERY SAVER IS ON"),
          say("It makes your device slower, so the test would find a level that is too low. Turn it off first."));
    } else if (isHot(power) || batteryWarmth() >= HOT_BATTERY) {
      askBeforeTest(say("YOUR DEVICE IS HOT"),
          say("That makes it slower, so the test would find a level that is too low. Let it cool down first."));
    } else {
      startNewTest();
    }
  }

  /** Android tells since version 10. */
  private static boolean isHot(PowerManager power) {
    return Build.VERSION.SDK_INT >= 29 && power.getCurrentThermalStatus() >= PowerManager.THERMAL_STATUS_MODERATE;
  }

  /** In tenths of a degree Celsius. */
  private int batteryWarmth() {
    Intent battery = registerReceiver(null, new IntentFilter(Intent.ACTION_BATTERY_CHANGED));
    return battery == null ? 0 : battery.getIntExtra(BatteryManager.EXTRA_TEMPERATURE, 0);
  }

  private void askBeforeTest(String title, String why) {
    menu.ask(title, why, new String[] {say("START ANYWAY"), say("LATER")}, this::startNewTest);
  }

  private void startNewTest() {
    pictureSearch.forget();
    startTest(options.testEnvironment());
  }

  void startTest(String settings) {
    isTesting = true;
    startOnceChipIsKnown(
        settings + " " + TEST_RACE + " " + GameActivity.TEST_RESULT + options.newTestResult().getPath());
  }

  private void showTestResult() {
    boolean wasStopped = options.wasTestStopped();
    DeviceTest test = options.takeTestResult();
    menu.show(MenuView.Page.TEST);
    if (wasStopped) {
      return;
    }
    if (pictureSearch.hasFailed()) {
      menu.ask(say("PICTURE NOT RIGHT"),
          say("The picture is not right on this device, and no other way to draw it helped.") + " "
              + say("Save the log, then you can report it on GitHub."),
          new String[] {say("SAVE LOG"), say("LATER")}, logTransfer::offer, () -> tellTestResult(test));
      return;
    }
    tellTestResult(test);
  }

  private void tellTestResult(DeviceTest test) {
    if (test == null) {
      menu.ask(say("TEST CRASHED"), say("The test crashed before there was a result."),
          new String[] {say("AGAIN"), say("LATER")}, this::checkBeforeTest);
      return;
    }
    boolean hasCrashed = test.failed() >= 0;
    String title = say(hasCrashed ? "TEST CRASHED" : "TEST DONE");
    String crash = hasCrashed
        ? say("The test crashed at %s, so that may be too heavy for this device.", Options.levelName(test.failed()))
        : "";
    int best = options.frameRates.bestLevel(test);
    if (best == options.chosenLevel() || !test.canHave(best)) {
      if (hasCrashed) {
        menu.ask(title, crash, new String[] {say("OK")});
      }
      return;
    }
    String name = Options.levelName(best);
    int rate = options.frameRates.at(test, best, true);
    String advice = rate < SMOOTH
        ? say("%s fits this device best, but expect only about %s frames a second when it is hot.", name, rate)
        : say("%s fits this device best. You can still change every level afterwards.", name);
    int steadyRate = test.steadyRate(best);
    if (steadyRate > 60) {
      advice += "\n\n" + say("It also keeps to %s frames a second there. You choose that at Settings.", steadyRate);
    }
    menu.ask(title, hasCrashed ? crash + "\n\n" + advice : advice,
        new String[] {say("CHOOSE %s", name), say("SEE RESULT")}, () -> {
          options.choose(best);
          menu.invalidate();
        });
  }

  // ---- the mods

  @Override
  public Mods mods() {
    if (mods == null || !mods.isFor(files.folder)) { // (the game may have gone to a card)
      mods = new Mods(getApplicationContext(), files.folder, () -> menu.invalidate(), this::tellRival);
    }
    return mods;
  }

  @Override
  public void searchMods() {
    AlertDialog.Builder dialog =
        new AlertDialog.Builder(this).setNegativeButton(say("ALL MODS"), (shown, button) -> search(""));
    askText(dialog, say("SEARCH"), mods().search(), EditorInfo.IME_ACTION_SEARCH, this::search);
  }

  /** Lets the player type something, over the menu. */
  private void askText(
      AlertDialog.Builder builder, String title, String now, int keyboardAction, Consumer<String> then) {
    EditText text = new EditText(this);
    text.setSingleLine();
    text.setInputType(InputType.TYPE_CLASS_TEXT);
    text.setImeOptions(keyboardAction | EditorInfo.IME_FLAG_NO_EXTRACT_UI);
    text.setText(now);
    text.selectAll();
    String go = keyboardAction == EditorInfo.IME_ACTION_SEARCH ? title : say("OK");
    AlertDialog dialog = builder.setTitle(title)
                             .setView(text)
                             .setPositiveButton(go, (shown, button) -> then.accept(text.getText().toString()))
                             .create();
    text.setOnEditorActionListener((view, action, event) -> {
      then.accept(text.getText().toString());
      dialog.dismiss();
      return true;
    });
    dialog.getWindow().setSoftInputMode(WindowManager.LayoutParams.SOFT_INPUT_STATE_ALWAYS_VISIBLE);
    dialog.setOnDismissListener(gone -> SystemBars.hide(getWindow()));
    dialog.show();
    text.requestFocus();
  }

  private void search(String text) {
    menu.show(MenuView.Page.MODS);
    mods().setSearch(text);
  }

  @Override
  public void tellRival(Mod mod) {
    Mod rival = mods().library.isOn(mod) ? mods().library.rivalOf(mod) : null;
    if (rival != null) {
      tell(say("THE SAME FILES"), say("%s changes some of the same files as %s. The one that you turned on last counts.",
          menu.known(mod.name), menu.known(rival.name)));
    }
  }

  @Override
  public void openPage(String url) {
    try {
      startActivity(new Intent(Intent.ACTION_VIEW, Uri.parse(url)));
    } catch (ActivityNotFoundException e) {
      showOverAll(url);
    }
  }

  // ---- the files, the progress and new versions

  /** Who chooses the game again, does without the card that is gone. */
  private void leaveGoneCard() {
    if (files.place.isGone()) {
      goToOtherPlace();
    }
  }

  @Override
  public void chooseFolder() {
    leaveGoneCard();
    openChooser(new Intent(Intent.ACTION_OPEN_DOCUMENT_TREE), CHOOSE_FOLDER);
  }

  @Override
  public void chooseFile() {
    leaveGoneCard();
    openChooser(anyFile(), CHOOSE_FILE);
  }

  @Override
  public void copyFiles() {
    if (menu.status.copying != null) {
      return;
    }
    if (files.willTakeIcon()) {
      // (now, as nobody may be there any more at the end; for the PC version's icon the game doesn't wait)
      installPermission.askAndDo(fileIntake::copy, !files.isIosChosen());
    } else {
      fileIntake.copy();
    }
  }

  private void goToOtherPlace() {
    String problem = files.moveToOtherPlace(null);
    lookForFiles();
    menu.status.problem = problem;
    menu.show(MenuView.Page.FILES);
  }

  @Override
  public void changePlace() {
    if (menu.status.copying != null || menu.status.looking != null) {
      return;
    }
    if (files.sizeHere() == 0) { // nothing to move: it only comes there
      goToOtherPlace();
      return;
    }
    long size = files.sizeHere() >> 20;
    menu.ask(say("MOVE THE GAME?"),
        files.place.isOnCard()
            ? say("The game's files (%s MB) go from the SD card back to this device.", size)
            : say("The game's files (%s MB) go to the SD card. The game can only be played with that card in the device.", size),
        new String[] {say("MOVE"), say("BACK")}, fileIntake::move);
  }

  @Override
  public void chooseDriver() {
    driverChoice.ask();
  }

  // ---- racing together

  @Override
  public void chooseName() {
    askText(new AlertDialog.Builder(this), say("YOUR NAME"), options.online.name(), EditorInfo.IME_ACTION_DONE, name -> {
      options.online.setName(name);
      menu.invalidate();
    });
  }

  @Override
  public void joinFriend() {
    if (!options.online.isOn()) {
      menu.ask(say("FRIEND'S CODE"), say("Choose Wi-Fi or Internet at Play together first, the same as your friend."),
          new String[] {say("OK")}, menu::invalidate);
      return;
    }
    askText(new AlertDialog.Builder(this), say("FRIEND'S CODE"), "", EditorInfo.IME_ACTION_GO, typed -> {
      String code = Online.code(typed);
      if (code.isEmpty()) {
        menu.ask(say("FRIEND'S CODE"), say("A code has %s letters and digits.", Online.CODE_LENGTH),
            new String[] {say("OK")}, menu::invalidate);
      } else {
        play(Online.environmentFor(code));
      }
    });
  }

  @Override
  public void exportSave() {
    saveTransfer.offerExport();
  }

  @Override
  public void importSave() {
    saveTransfer.offerImport();
  }

  @Override
  public void saveLog() {
    logTransfer.offer();
  }

  @Override
  public void lookForUpdate() {
    updateOffer.look();
  }
}
