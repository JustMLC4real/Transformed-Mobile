package nl.sasrt.sound;

import java.io.File;
import java.util.concurrent.ExecutorService;
import java.util.concurrent.Executors;
import nl.sasrt.files.PcVersion;

/**
 * The start screen's sound: the game's own menu music and menu sounds, played as the game does
 * (host/sound/menu_sound.cpp). It plays from the player's own files, and is silent until those are there.
 */
public final class Sound {
  // The menus' sounds, by the names of the game's events.
  public static final String NAVIGATE = "Play_FE_Navigate";
  public static final String SELECT = "Play_FE_Select";
  public static final String BACK = "Play_FE_Back";
  public static final String PAGE = "Play_Small_Pane_On";
  public static final String PAGE_OFF = "Play_Small_Pane_Off";
  public static final String QUESTION = "Play_Blue_Box_Open";
  public static final String QUESTION_OFF = "Play_Blue_Box_Close";

  // The slot machine's.
  public static final String COIN = "Play_HUD_Coin";
  public static final String REELS = "Play_HUD_Fruitmachine_Spin";
  public static final String REELS_OFF = "Stop_HUD_Fruitmachine_Spin";
  public static final String WIN = "Play_HUD_Fruitmachine_Win";
  public static final String LOSE = "Play_HUD_Fruitmachine_Lose";
  /** Each of the three reels as it stops. */
  public static final String[] REEL_STOPS = {
      "Play_HUD_Fruitmachine_stop01", "Play_HUD_Fruitmachine_stop02", "Play_HUD_Fruitmachine_stop03"};

  // The music, by the game's own names. Loading is here the whole piece, of which the game itself plays only the first
  // quarter (host/sound/menu_sound.cpp).
  public static final String MUSIC_COPYING = "Loading";
  public static final String MUSIC_MENU = "MainMenu";
  public static final String MUSIC_OPTIONS = "Options";

  /** One after the other, and never waited for by the screen. */
  private static final ExecutorService ORDER = Executors.newSingleThreadExecutor();

  private static boolean isLoaded;

  private static native void start(String sounds, String options);

  private static native void stop();

  private static native void music(String state);

  private static native void play(String event);

  /**
   * Starts with this music, out of the start screen's own small packages (Sounds), or else out of the folder with the
   * game's files.
   */
  public static void on(File appFolder, File gameFolder, String music) {
    ORDER.execute(() -> {
      File small = Sounds.folder(appFolder);
      if (Sounds.areIn(small)) {
        begin(small, gameFolder, music);
      } else if (isGameIn(gameFolder)) {
        begin(gameFolder, gameFolder, music);
      }
    });
  }

  private static void begin(File sounds, File gameFolder, String music) {
    if (!isLoaded) {
      System.loadLibrary("sasrt");
      isLoaded = true;
    }
    music(music);
    start(sounds.getPath(), gameFolder.getPath());
  }

  private static boolean isGameIn(File folder) {
    for (String name : new String[] {Sounds.BANKS, Sounds.STREAMS, PcVersion.PROGRAM}) {
      if (!new File(folder, name).isFile()) {
        return false;
      }
    }
    return true;
  }

  public static void off() {
    ORDER.execute(() -> {
      if (isLoaded) {
        stop();
      }
    });
  }

  /** Changes to other music. */
  public static void turnTo(String music) {
    ORDER.execute(() -> {
      if (isLoaded) {
        music(music);
      }
    });
  }

  public static void make(String event) {
    ORDER.execute(() -> {
      if (isLoaded) {
        play(event);
      }
    });
  }
}
