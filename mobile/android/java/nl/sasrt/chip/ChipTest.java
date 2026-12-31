package nl.sasrt.chip;

import android.app.Activity;
import android.content.ComponentName;
import android.content.Context;
import android.content.Intent;
import android.content.ServiceConnection;
import android.graphics.Bitmap;
import android.os.Build;
import android.os.Handler;
import android.os.IBinder;
import android.os.Looper;
import android.util.Log;
import android.view.Surface;
import android.widget.FrameLayout;
import java.io.File;
import java.io.IOException;
import java.nio.charset.StandardCharsets;
import java.nio.file.Files;
import java.nio.file.StandardOpenOption;
import java.util.ArrayList;
import java.util.List;
import nl.sasrt.common.AppProcess;
import nl.sasrt.common.SafeFiles;
import nl.sasrt.files.GamePlace;
import nl.sasrt.files.PlayerDriver;
import nl.sasrt.install.Updater;
import nl.sasrt.settings.Renderer;

/**
 * Tries the graphics chip with small pictures of which it is known what must come out (host/chip), and finds the ways
 * around what it gets wrong. That is done once for each graphics driver and version of the app, before the first game;
 * it takes a second or two on a chip that has nothing wrong.
 */
public final class ChipTest {
  /** What was found in words, for the log that a player can send (RunLogs). */
  public static final String REPORT = "chip_test.txt";

  private static final String KNOWN = "known.txt";
  private static final String RESULT = "result.txt"; // (chip_service.cpp)
  private static final long STEP = 50; // milliseconds
  private static final long STARTING = 10000;
  /** A chip that takes longer for one picture hangs. */
  private static final long LONGEST = 8000;

  private final Activity context;
  private final PlayerDriver playerDriver;
  private final Handler later = new Handler(Looper.getMainLooper());
  private final File folder;
  private final StringBuilder report = new StringBuilder();
  private FrameLayout frame;
  private boolean isBusy;
  private Runnable then;

  public ChipTest(Activity context) {
    this.context = context;
    playerDriver = new PlayerDriver(context);
    folder = new File(context.getFilesDir(), "chip");
  }

  /** What the menu is in, for a window behind it. */
  public void setFrame(FrameLayout frame) {
    this.frame = frame;
  }

  /** What the test depends on: the renderer, and the driver, which comes with Android or is the player's own. */
  private String subject() {
    return Updater.version(context) + " " + Build.FINGERPRINT + " " + (playerDriver.isUsed() ? playerDriver.name() : "")
        + " " + Renderer.environment(context) + GamePlace.standingOptions(context);
  }

  /** The ways to take, for the game; null when the chip has not been tested yet. */
  private String known() {
    try {
      List<String> lines = Files.readAllLines(new File(folder, KNOWN).toPath());
      return lines.size() == 2 && lines.get(0).equals(subject()) ? lines.get(1) : null;
    } catch (IOException | RuntimeException e) {
      return null;
    }
  }

  /** For the game; ends with a space when there is anything. */
  public String environment() {
    String ways = known();
    return ways == null ? "" : ways;
  }

  private List<Way> ways() {
    return Way.all(Renderer.isDxvk(context), Renderer.canBeDxvk(context),
        playerDriver.isUsed() && PlayerDriver.isAdreno());
  }

  /** For the game: the ways that are not taken yet and can change how it draws. */
  public List<String> otherWays() {
    List<String> others = new ArrayList<>();
    for (Way way : ways()) {
      if (!way.isForScreen() && !environment().contains(way.option)) {
        others.add(way.option);
      }
    }
    return others;
  }

  /** Takes one of those, too, from now on: with it the device test's race looks right (PictureSearch). */
  public void add(String way) {
    try {
      know(subject(), environment() + way + " ");
    } catch (IOException e) {
      Log.w("sasrt", "the way " + way + ": " + e);
    }
  }

  /** Something that belongs in the report, but was found later. */
  public void note(String line) {
    try {
      Files.write(new File(GamePlace.inside(context), REPORT).toPath(), (line + "\n").getBytes(StandardCharsets.UTF_8),
          StandardOpenOption.CREATE, StandardOpenOption.APPEND);
    } catch (IOException e) {
      Log.w("sasrt", "the chip test's report: " + e);
    }
  }

  private void know(String subject, String ways) throws IOException {
    SafeFiles.write(new File(folder, KNOWN), (subject + "\n" + ways + "\n").getBytes(StandardCharsets.UTF_8));
  }

  public boolean isNeeded() {
    return known() == null;
  }

  /** Does this once the chip is known: at once, or after the test. On the main thread, as is what it does. */
  public void prepare(Runnable then) {
    this.then = then;
    if (isBusy) {
      return;
    }
    if (!isNeeded()) {
      finish();
      return;
    }
    isBusy = true;
    String subject = subject();
    new Thread(() -> {
      test(subject);
      later.post(() -> {
        isBusy = false;
        finish();
      });
    }, "chip test").start();
  }

  /** The player no longer waits for it; the test itself goes on. */
  public void forget() {
    then = null;
  }

  private void finish() {
    Runnable next = then;
    then = null;
    if (next != null) {
      next.run();
    }
  }

  private void test(String subject) {
    report.setLength(0);
    report.append(Renderer.isDxvk(context) ? "DXVK" : "JustVK").append('\n');
    try {
      know(subject, findWays());
    } catch (IOException | RuntimeException e) { // (Android starts no service when the app has just left the screen)
      Log.w("sasrt", "the chip test: " + e);
      report.append(e).append('\n');
    }
    try {
      SafeFiles.write(new File(GamePlace.inside(context), REPORT), report.toString().getBytes(StandardCharsets.UTF_8));
    } catch (IOException e) {
      Log.w("sasrt", "the chip test's report: " + e);
    }
  }

  /** Adds up the ways that each make it better, until nothing is wrong. */
  private String findWays() {
    ChipResult best = run("");
    if (best != null && !best.isFine()) {
      best = run(""); // (a device that is busy, just after an update for instance, may be too late once)
    }
    if (best == null || best.isFine()) {
      return ""; // (without a device the game tells what is the matter)
    }
    List<Way> ways = new ArrayList<>();
    boolean isPlayers = playerDriver.isUsed(); // (then there is another one to go back to)
    for (Way way : Way.inOrderFor(best, ways(), isPlayers)) {
      ways.add(way);
      ChipResult result = run(options(ways));
      if (result == null || !result.isBetterThan(best) || !isSoAgain(options(ways), result)) {
        ways.remove(way);
        continue;
      }
      best = result;
      if (best.isFine()) {
        leaveOutNeedless(ways);
        break;
      }
    }
    report.append("taken: ").append(ways.isEmpty() ? "nothing" : options(ways)).append('\n');
    report.append("left: ").append(best).append('\n');
    if (isPlayers && best.isUnseen()) {
      playerDriver.reject();
    }
    return options(ways);
  }

  /** The last one may do what those before it were taken for. */
  private void leaveOutNeedless(List<Way> ways) {
    for (Way way : ways.subList(0, ways.size() - 1).toArray(new Way[0])) {
      List<Way> fewer = new ArrayList<>(ways);
      fewer.remove(way);
      ChipResult result = run(options(fewer));
      if (result != null && result.isFine() && isSoAgain(options(fewer), result)) {
        ways.remove(way);
      }
    }
  }

  private static String options(List<Way> ways) {
    StringBuilder options = new StringBuilder();
    for (Way way : ways) {
      options.append(way.option).append(' ');
    }
    return options.toString();
  }

  /** Some faults come and go: a way that seemed to help has to do so twice. */
  private boolean isSoAgain(String ways, ChipResult result) {
    ChipResult again = run(ways);
    return again != null && again.isDone() == result.isDone() && result.wrong.containsAll(again.wrong);
  }

  /** Null when there was nothing to see: no device, or not in time. */
  private ChipResult run(String ways) {
    ChipScreen screen = new ChipScreen(context, frame); // (each process needs a window that no other has drawn in)
    try {
      return run(ways, screen);
    } finally {
      screen.close();
    }
  }

  private ChipResult run(String ways, ChipScreen screen) {
    File file = new File(folder, RESULT);
    folder.mkdirs();
    AppProcess.kill(context, AppProcess.CHIP_TEST);
    waitUntilGone();
    file.delete();
    String all = "SASRT_CHIPTEST=1 " + GamePlace.standingOptions(context) + Renderer.environment(context)
        + playerDriver.environment() + ways;
    Intent start = new Intent(context, ChipService.class)
                       .putExtra(ChipService.FOLDER, folder.getPath())
                       .putExtra(ChipService.OPTIONS, all);
    Surface surface = screen.open();
    if (surface != null && surface.isValid()) { // (else only the drawing is tested)
      start.putExtra(ChipService.SURFACE, surface)
          .putExtra(ChipService.WIDTH, screen.width())
          .putExtra(ChipService.HEIGHT, screen.height());
    }
    context.startService(start);
    ServiceConnection connection = new Tie();
    context.bindService(start, connection, Context.BIND_IMPORTANT);
    long began = System.currentTimeMillis();
    ChipResult result = null;
    while (true) {
      sleep();
      ChipResult now = ChipResult.read(file);
      result = now == null ? result : now;
      long since = System.currentTimeMillis() - (result == null ? began : file.lastModified());
      boolean isGone = result != null && !AppProcess.isRunning(context, AppProcess.CHIP_TEST);
      if (result != null && result.isShown) {
        Bitmap seen = screen.read(); // (before the process ends, as the picture goes with it)
        result.addScreen(seen == null || ShownPicture.isIn(seen));
        report.append(seen == null ? "the screen can't be read; " : "");
        break;
      }
      if (result != null && result.isDone() || isGone || since > (result == null ? STARTING : LONGEST)) {
        break;
      }
    }
    context.unbindService(connection);
    AppProcess.kill(context, AppProcess.CHIP_TEST);
    report.append(ways.isEmpty() ? "as it is" : ways.trim())
        .append(": ")
        .append(result == null ? "no result" : result)
        .append(", ")
        .append(System.currentTimeMillis() - began)
        .append(" ms\n");
    return result;
  }

  /** Android gives a service that is tied to what is on the screen as much of the processor as that has. */
  private static final class Tie implements ServiceConnection {
    @Override
    public void onServiceConnected(ComponentName name, IBinder service) {
    }

    @Override
    public void onServiceDisconnected(ComponentName name) {
    }
  }

  private void waitUntilGone() {
    for (int i = 0; i < 40 && AppProcess.isRunning(context, AppProcess.CHIP_TEST); i++) {
      sleep();
    }
  }

  private static void sleep() {
    try {
      Thread.sleep(STEP);
    } catch (InterruptedException e) {
      Thread.currentThread().interrupt();
    }
  }
}
