package nl.sasrt.settings;

import android.content.Context;
import android.content.SharedPreferences;
import android.hardware.Sensor;
import android.hardware.SensorManager;
import android.util.Log;
import android.view.Display;
import java.io.File;
import java.io.IOException;
import java.util.ArrayList;
import java.util.Arrays;
import java.util.List;
import java.util.stream.Collectors;
import nl.sasrt.common.Words;
import nl.sasrt.files.Art;
import nl.sasrt.files.PlayerDriver;

/**
 * What the player can set: five levels of the picture, each with changes of the player's own, the languages, the
 * touch controls, the quick start, the frame counter, everything unlocked and racing together. Kept in the app's preferences called
 * "menu".
 */
public final class Options {
  public static final String[] LEVELS = {"verylow", "low", "medium", "high", "ultra"};
  public static final int VERY_LOW = 0;
  public static final int LOW = 1;
  public static final int HIGH = 3;

  private static final String STORE = "menu";
  private static final String LEVEL_KEY = "chosenlevel";
  /** Up to version 1.12: the number of the level, when there was none under Low. */
  private static final String OLD_LEVEL_KEY = "level";
  private static final String CONTROLS_KEY = "touchcontrols";
  private static final String TILT_KEY = "tilt";
  /** Tells the game whether to steer by tilting. Without it the game goes by what was chosen there up to version 1.14. */
  private static final String TILT = "SART_TILT=";
  /** What tells the game to open everything, and GameActivity to give it another save. */
  public static final String ALL_UNLOCKED = "SART_UNLOCKALL=1";
  /** Among them, with one of READOUTS, when the player wants to see numbers over the picture (Readout). */
  public static final String READOUT = "SASRT_SHOWFPS=";

  private static final String QUICK_START_KEY = "quickstart";
  private static final String HORNET_SHAKE_KEY = "hornetshake";
  private static final String UNLOCK_ALL_KEY = "unlockall";
  /** Up to version 1.15: whether the frames a second are shown. */
  private static final String OLD_READOUT_KEY = "showfps";
  private static final String READOUT_KEY = "readout";
  private static final String TOUCH_SHAKE_KEY = "touchshake";
  private static final String SHAKE_KEY = "shake";
  private static final String TEST_OFFERED_KEY = "asked";

  public final Setting[] settings;
  /** The levels as they come: for each a value for every setting. */
  final int[][] defaults;
  public final LanguageChoice launcherLanguage;
  public final LanguageChoice gameLanguage;
  public final LogoColour logoColour;
  public final FrameRates frameRates = new FrameRates(this);
  private final Context context;
  private final Art art;
  public final PlayerDriver playerDriver;
  public final Online online;
  private final SharedPreferences store;
  private final File testResult;
  /** Of a test that still runs, or was left: the last result stays until there is a new one. */
  private final File newTestResult;
  private int chosenLevel;

  public Options(Context context, Display display) {
    this.context = context;
    store = store(context);
    art = new Art(context);
    playerDriver = new PlayerDriver(context);
    online = new Online(context, store);
    testResult = new File(context.getFilesDir(), "test.txt");
    newTestResult = new File(context.getFilesDir(), "newtest.txt");
    settings = SettingList.forScreen(display);
    defaults = SettingList.levels();
    launcherLanguage = LanguageChoice.ofLauncher(store);
    gameLanguage = LanguageChoice.ofGame(store);
    logoColour = new LogoColour(context, store);
    chosenLevel = keptLevel();
  }

  static SharedPreferences store(Context context) {
    return context.getSharedPreferences(STORE, Context.MODE_PRIVATE);
  }

  /** Has the start screen speak the chosen language: before anything else is made, as the settings have names. */
  public static void chooseWords(Context context) {
    Words.choose(store(context).getString(LanguageChoice.LAUNCHER_KEY, ""));
  }

  // ---- the levels

  private int keptLevel() {
    int kept = Arrays.asList(LEVELS).indexOf(store.getString(LEVEL_KEY, ""));
    return kept >= 0 ? kept : store.getInt(OLD_LEVEL_KEY, HIGH - 1) + 1;
  }

  public static String levelName(int level) {
    return Words.say(new String[] {"VERY LOW", "LOW", "MEDIUM", "HIGH", "ULTRA"}[level]);
  }

  public int chosenLevel() {
    return chosenLevel;
  }

  public void choose(int level) {
    chosenLevel = level;
    store.edit().putString(LEVEL_KEY, LEVELS[level]).apply();
  }

  /** Where the player's change of a setting is kept. */
  private String key(int level, int setting) {
    return LEVELS[level] + "." + settings[setting].key;
  }

  int get(int level, int setting) {
    int value = store.getInt(key(level, setting), defaults[level][setting]);
    // up to version 1.15 it was kept as 1
    return setting == SettingList.MOTION_BLUR && value != 0 ? SettingList.FULL_BLUR : value;
  }

  public String label(int level, int setting) {
    return settings[setting].labels[index(level, setting)];
  }

  /** Which of the setting's values it has. */
  public int index(int level, int setting) {
    return settings[setting].indexOf(get(level, setting));
  }

  public boolean isChanged(int level, int setting) {
    return get(level, setting) != defaults[level][setting];
  }

  public boolean isChanged(int level) {
    for (int i = 0; i < settings.length; i++) {
      if (isChanged(level, i)) {
        return true;
      }
    }
    return false;
  }

  /** Sets the chosen level's setting one value further or back; false at the end. */
  public boolean step(int setting, int by) {
    int[] values = settings[setting].values;
    int index = index(chosenLevel, setting) + by;
    if (index < 0 || index >= values.length) {
      return false;
    }
    SharedPreferences.Editor editor = store.edit();
    if (values[index] == defaults[chosenLevel][setting]) {
      editor.remove(key(chosenLevel, setting));
    } else {
      editor.putInt(key(chosenLevel, setting), values[index]);
    }
    editor.apply();
    return true;
  }

  /** The level as it comes. */
  public void restore(int level) {
    SharedPreferences.Editor editor = store.edit();
    for (int i = 0; i < settings.length; i++) {
      editor.remove(key(level, i));
    }
    editor.apply();
  }

  /** The level as it comes, but with the resolution that suits the phone. */
  public void optimize(DeviceTest test, int level) {
    int resolution = frameRates.bestResolution(test, level);
    restore(level);
    if (resolution != defaults[level][SettingList.RESOLUTION]) {
      store.edit().putInt(key(level, SettingList.RESOLUTION), resolution).apply();
    }
  }

  public boolean isOptimized(DeviceTest test, int level) {
    for (int i = 0; i < settings.length; i++) {
      if (i != SettingList.RESOLUTION && isChanged(level, i)) {
        return false;
      }
    }
    return get(level, SettingList.RESOLUTION) == frameRates.bestResolution(test, level);
  }

  // ---- the touch controls: with the buttons, race screen and pause menu of the mobile (iOS) version or of the Windows
  // version, or steering by tilting the device, with those of the mobile version

  public enum Controls { MOBILE, WINDOWS, TILT }

  public Controls controls() {
    if (hasTiltSensor() && store.getBoolean(TILT_KEY, oldTilt(context).exists())) {
      return Controls.TILT;
    }
    return art.isOnlyWindows() || store.getBoolean(CONTROLS_KEY, false) ? Controls.WINDOWS : Controls.MOBILE;
  }

  private Controls controlsBeside(int way) {
    List<Controls> all = new ArrayList<>(Arrays.asList(Controls.values()));
    if (art.isOnlyWindows()) {
      all.remove(Controls.MOBILE);
    }
    if (!hasTiltSensor()) {
      all.remove(Controls.TILT);
    }
    int index = all.indexOf(controls()) + way;
    return index >= 0 && index < all.size() ? all.get(index) : null;
  }

  public boolean canStepControls(int way) {
    return controlsBeside(way) != null;
  }

  /** False at the end. */
  public boolean stepControls(int way) {
    Controls chosen = controlsBeside(way);
    if (chosen == null) {
      return false;
    }
    store.edit().putBoolean(TILT_KEY, chosen == Controls.TILT).putBoolean(CONTROLS_KEY, chosen == Controls.WINDOWS).apply();
    return true;
  }

  public String controlsLabel() {
    switch (controls()) {
      case WINDOWS:
        return "Windows";
      case TILT:
        return Words.say("Tilt");
      default:
        return "Android/iOS";
    }
  }

  private boolean hasTiltSensor() {
    SensorManager sensors = context.getSystemService(SensorManager.class);
    return sensors.getDefaultSensor(Sensor.TYPE_GRAVITY) != null
        || sensors.getDefaultSensor(Sensor.TYPE_ACCELEROMETER) != null;
  }

  /** There when the player steers by tilting, chosen in the game's own menu: it had that choice up to version 1.14. */
  private static File oldTilt(Context context) {
    return new File(context.getFilesDir(), "tilts");
  }

  /** From the game, which steers by tilting now; it is another process than the start screen, so this is a file. */
  public static void noteTilt(Context context, String environment) {
    if (environment.contains(TILT)) {
      return;
    }
    try {
      oldTilt(context).createNewFile();
    } catch (IOException e) {
      Log.w("sasrt", "steering by tilting: " + e);
    }
  }

  /** Also without an iOS version, or with one of which the app can't make the mobile buttons and screens. */
  private boolean looksLikeWindows() {
    return art.isOnlyWindows() || controls() == Controls.WINDOWS;
  }

  /** Of the touch controls that are chosen. */
  public ButtonPlaces buttonPlaces() {
    return new ButtonPlaces(context, looksLikeWindows(), controls() == Controls.TILT);
  }

  /** Whether the player moved buttons of the touch controls that are chosen, or changed their size. */
  public boolean hasOwnButtonPlaces() {
    return buttonPlaces().isChanged();
  }

  // ---- what draws

  public boolean canUseDxvk() {
    return Renderer.canBeDxvk(context);
  }

  public boolean usesDxvk() {
    return Renderer.isDxvk(context);
  }

  public void setUsesDxvk(boolean on) {
    Renderer.setDxvk(context, on);
  }

  // ---- the quick start: straight to the title screen, without the logos and the movie before it

  public boolean hasQuickStart() {
    return store.getBoolean(QUICK_START_KEY, false);
  }

  public void setQuickStart(boolean on) {
    store.edit().putBoolean(QUICK_START_KEY, on).apply();
  }

  // ---- AGES's car rocks as the Hornet of Daytona USA (guest/src/HornetShake.cpp)

  public boolean hasHornetShake() {
    return store.getBoolean(HORNET_SHAKE_KEY, false);
  }

  public void setHornetShake(boolean on) {
    store.edit().putBoolean(HORNET_SHAKE_KEY, on).apply();
  }

  // ---- everything unlocked, on a save of its own (GameActivity)

  public boolean hasAllUnlocked() {
    return store.getBoolean(UNLOCK_ALL_KEY, false);
  }

  public void setAllUnlocked(boolean on) {
    store.edit().putBoolean(UNLOCK_ALL_KEY, on).apply();
  }

  // ---- numbers over the picture (Readout): nothing, or with each step one more of them

  private static final String[] READOUTS = {"Off", "FPS", "FPS, memory", "FPS, memory, heat"};

  public int readout() {
    return store.getInt(READOUT_KEY, store.getBoolean(OLD_READOUT_KEY, false) ? 1 : 0);
  }

  public String readoutLabel() {
    return Words.say(READOUTS[readout()]);
  }

  public boolean canStepReadout(int way) {
    int wanted = readout() + way;
    return wanted >= 0 && wanted < READOUTS.length;
  }

  /** False at the end. */
  public boolean stepReadout(int way) {
    if (!canStepReadout(way)) {
      return false;
    }
    store.edit().putInt(READOUT_KEY, readout() + way).apply();
    return true;
  }

  // ---- how strongly the phone itself shakes when the player steers by touch

  private static final int[] TOUCH_SHAKES = {0, 50, 100, 150}; // percent
  private static final String[] TOUCH_SHAKE_NAMES = {"Off", "Weak", "Normal", "Strong"};
  private static final int NORMAL_SHAKE = 2;

  private int touchShakeStep() {
    return store.getInt(TOUCH_SHAKE_KEY, NORMAL_SHAKE);
  }

  /** A percentage of what the game asks for; 0: not at all. */
  public int touchShake() {
    return TOUCH_SHAKES[touchShakeStep()];
  }

  public String touchShakeLabel() {
    return Words.say(TOUCH_SHAKE_NAMES[touchShakeStep()]);
  }

  public boolean canStepTouchShake(int way) {
    int wanted = touchShakeStep() + way;
    return wanted >= 0 && wanted < TOUCH_SHAKES.length;
  }

  /** False at the end. */
  public boolean stepTouchShake(int way) {
    if (!canStepTouchShake(way)) {
      return false;
    }
    store.edit().putInt(TOUCH_SHAKE_KEY, touchShakeStep() + way).apply();
    return true;
  }

  // ---- how strong a controller shakes

  public static final int SHAKE_STEP = 10;
  public static final int MOST_SHAKE = 200;

  /** A percentage of what the game asks for; 0: not at all. */
  public int shakeStrength() {
    return store.getInt(SHAKE_KEY, 100);
  }

  public void setShakeStrength(int percent) {
    store.edit().putInt(SHAKE_KEY, percent).apply();
  }

  // ---- for the game

  /** The settings as the game takes them, with this level as the player has it. */
  public String environment(int level) {
    return environment(level, false);
  }

  /** The same, but with the level as it comes: without the player's changes. */
  public String environmentAsItComes(int level) {
    return environment(level, true);
  }

  private String environment(int level, boolean asItComes) {
    StringBuilder text = new StringBuilder();
    for (int i = 0; i < settings.length; i++) {
      int value = asItComes ? defaults[level][i] : get(level, i);
      text.append(settings[i].variable).append('=').append(value).append(' ');
    }
    text.append("SART_TOUCHMODE=").append(looksLikeWindows() ? "windows" : "mobile").append(' ');
    if (store.contains(TILT_KEY) || oldTilt(context).exists()) {
      text.append(TILT).append(controls() == Controls.TILT ? 1 : 0).append(' ');
    }
    text.append(buttonPlaces().environment());
    text.append(playerDriver.environment());
    text.append(Renderer.environment(context));
    text.append(logoColour.environment());
    if (hasHornetShake()) {
      text.append("SART_HORNETSHAKE=1 ");
    }
    if (hasQuickStart()) {
      text.append("SART_SKIPINTRO=1 ");
    }
    if (hasAllUnlocked()) {
      text.append(ALL_UNLOCKED).append(' ');
    }
    if (!asItComes) { // (the device's test races alone)
      text.append(online.environment());
    }
    if (readout() > 0) {
      text.append(READOUT).append(readout()).append(' ');
    }
    if (touchShake() > 0) {
      text.append("SASRT_SHAKEDEVICE=").append(touchShake()).append(' '); // (host/windows/input.cpp, as the next)
    }
    if (shakeStrength() != 100) {
      text.append("SASRT_SHAKE=").append(shakeStrength()).append(' '); // (host/windows/input.cpp)
    }
    text.append("SART_LANGUAGE=").append(gameLanguage.language());
    return text.toString();
  }

  // ---- the device's test

  /** What is chosen while a race is loaded; the test has these of the Very low level all the time. */
  private static final List<String> LOADED =
      Arrays.asList("SART_TEXTURELEVEL", "SART_TEXTUREFILTER", "SART_MODELLEVEL");

  /** A level as it comes, but as the test draws it. */
  int[] valuesInTest(int level) {
    int[] values = defaults[level].clone();
    for (int i = 0; i < values.length; i++) {
      if (LOADED.contains(settings[i].variable)) {
        values[i] = defaults[VERY_LOW][i];
      }
    }
    return values;
  }

  /** For the game, to do the test: it starts at the lowest level, and has all of them to go through. */
  public String testEnvironment() {
    return testEnvironment(VERY_LOW, LEVELS.length - 1);
  }

  /** The same, with only this level. */
  public String testEnvironment(int level) {
    return testEnvironment(level, level);
  }

  private String testEnvironment(int first, int last) {
    StringBuilder text = new StringBuilder(environmentAsItComes(VERY_LOW));
    text.append(" SART_HIDEHUD=1"); // (the app has a bar and a button of its own)
    text.append(" SART_WATERLEVEL=3"); // (room for the finest waves, which is made once)
    text.append(" SASRT_TESTRATES=")
        .append(Arrays.stream(settings[SettingList.FRAME_RATE].values)
                .filter(rate -> rate > 60)
                .mapToObj(String::valueOf)
                .collect(Collectors.joining(",")));
    text.append(" SASRT_TESTSTOP=").append(frameRates.slowestInTest()).append(" SASRT_TESTLEVELS=");
    for (int level = first; level <= last; level++) {
      text.append(level == first ? "" : ";").append(LEVELS[level]).append(':');
      String separator = "";
      for (int i = 0; i < settings.length; i++) {
        if (i != SettingList.FRAME_RATE && !LOADED.contains(settings[i].variable)) {
          text.append(separator).append(settings[i].variable).append('=').append(defaults[level][i]);
          separator = ",";
        }
      }
    }
    return text.toString();
  }

  /** Whether the player was asked at the first start to do the test. */
  public boolean wasTestOffered() {
    return store.getBoolean(TEST_OFFERED_KEY, false);
  }

  public void setTestOffered() {
    store.edit().putBoolean(TEST_OFFERED_KEY, true).apply();
  }

  /** Where the game writes what it measures in a test that begins now. */
  public File newTestResult() {
    newTestResult.delete();
    return newTestResult;
  }

  /** Whether the player ended the test that has just ended: its file is there, but empty (GameActivity). */
  public boolean wasTestStopped() {
    return newTestResult.exists() && newTestResult.length() == 0;
  }

  /** The level whose picture was not right in the test that has just ended, or -1. */
  public int wrongPicture() {
    return DeviceTest.wrongPicture(newTestResult);
  }

  /** Whether that test looked at the pictures, and they were all right. */
  public boolean werePicturesRight() {
    return DeviceTest.werePicturesRight(newTestResult);
  }

  /** What the test found that has just ended, which takes the place of the last result; null when it found nothing. */
  public DeviceTest takeTestResult() {
    DeviceTest found = DeviceTest.read(newTestResult);
    if (found != null) {
      newTestResult.renameTo(testResult);
    }
    return found;
  }

  /** What the test found, or null when there was none (yet). */
  public DeviceTest test() {
    return DeviceTest.read(testResult);
  }
}
