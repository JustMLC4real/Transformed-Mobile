package nl.sasrt.install;

import android.content.Context;
import android.content.pm.PackageInfo;
import android.content.pm.PackageManager;
import android.content.pm.Signature;
import android.os.Bundle;
import android.util.Log;
import java.io.File;
import java.io.FileOutputStream;
import java.io.IOException;
import java.io.InputStream;
import java.io.OutputStream;
import java.net.HttpURLConnection;
import java.security.GeneralSecurityException;
import java.security.MessageDigest;
import java.util.function.Consumer;
import nl.sasrt.common.Bytes;
import nl.sasrt.common.Web;
import nl.sasrt.common.Words;
import org.json.JSONException;
import org.json.JSONObject;

/**
 * New versions of the app: looks at its page of releases, fetches one when the player wants it, and hands it to
 * Android, which asks before it installs. Nothing about the player or the phone is sent; the player's files, progress
 * and settings are not touched by an update. (dev/android/update_test.py plays such a page, to try this.)
 */
public final class Updater {
  public interface Progress {
    void at(long bytes, long of);
  }

  // What scripts/android/build_apk.py puts in the manifest: where the releases are, and the checksum of their maker's
  // certificate.
  private static final String PAGE = "nl.sasrt.updates";
  private static final String MAKER = "nl.sasrt.maker";

  private static final long LARGEST_APP = 1L << 30;

  public static String version(Context context) {
    try {
      return context.getPackageManager().getPackageInfo(context.getPackageName(), 0).versionName;
    } catch (PackageManager.NameNotFoundException e) {
      return "0";
    }
  }

  private static Bundle manifestData(Context context) throws PackageManager.NameNotFoundException {
    return context.getPackageManager()
        .getApplicationInfo(context.getPackageName(), PackageManager.GET_META_DATA)
        .metaData;
  }

  /** A text that scripts/android/build_apk.py put in the manifest, or "". */
  public static String manifestText(Context context, String name) {
    try {
      Bundle data = manifestData(context);
      return data == null ? "" : data.getString(name, "");
    } catch (PackageManager.NameNotFoundException e) {
      return "";
    }
  }

  /** Looks for a newer version, and tells it; or why there is none to tell: "" when this one is the newest. */
  public static void look(Context context, Consumer<Release> found, Consumer<String> none) {
    String page = manifestText(context, PAGE);
    String version = version(context);
    if (page.isEmpty()) {
      none.accept(Words.say("This version does not know yet where its updates are."));
      return;
    }
    new Thread(() -> {
      try {
        Release release = new Release(new JSONObject(Web.read(page)));
        if (isGood(release, page) && release.isNewerThan(version)) {
          found.accept(release);
        } else {
          none.accept("");
        }
      } catch (IOException | JSONException | RuntimeException e) {
        Log.i("sasrt", "updates: " + e);
        none.accept(Words.say("Could not look for updates. Is your device connected to the internet?"));
      }
    }).start();
  }

  /** Whether it has a package of a possible size, that comes over the same kind of connection as the page. */
  private static boolean isGood(Release release, String page) {
    String protocol = page.substring(0, page.indexOf(':') + 3);
    return release.url != null && release.url.startsWith(protocol) && release.size > 0 && release.size < LARGEST_APP;
  }

  /**
   * Fetches it, makes sure that it is whole and really this app's, and gives it to Android. The end of it is told
   * later: null when Android is asking, else what went wrong.
   */
  public static void fetch(Context context, Release release, Progress progress, Consumer<String> end) {
    File fetched = new File(context.getCacheDir(), "update.apk");
    File own = ownApp(context);
    try {
      fetched.delete();
      if (context.getCacheDir().getUsableSpace() < release.size * 3) {
        throw new IOException(Words.say("there is not enough free space on the device."));
      }
      if (!download(release, fetched, progress) || !isOurs(context, fetched)) {
        throw new IOException(Words.say("this is not a good update"));
      }
      AppInstaller.install(context, Own.make(context, fetched, own) ? own : fetched, end);
    } catch (Exception e) {
      end.accept(Words.say("The update could not be fetched: %s", e.getMessage()));
    } finally {
      fetched.delete();
      own.delete();
    }
  }

  /** Whether what came is what the page of releases promised. */
  private static boolean download(Release release, File to, Progress progress) throws Exception {
    MessageDigest sum = MessageDigest.getInstance("SHA-256");
    HttpURLConnection connection = Web.connect(release.url);
    long done = 0;
    try (InputStream in = connection.getInputStream(); OutputStream out = new FileOutputStream(to)) {
      byte[] block = new byte[1 << 16];
      int count;
      while (done <= release.size && (count = in.read(block)) > 0) {
        out.write(block, 0, count);
        sum.update(block, 0, count);
        done += count;
        if (done <= release.size) {
          progress.at(done, release.size);
        }
      }
    }
    return done == release.size && (release.sha256 == null || release.sha256.equalsIgnoreCase(Bytes.hex(sum.digest())));
  }

  /**
   * The same app, newer, and signed by its maker. (Android looks at that itself too, but then it is already asking.)
   */
  private static boolean isOurs(Context context, File apk) throws Exception {
    PackageManager packages = context.getPackageManager();
    PackageInfo fetched = packages.getPackageArchiveInfo(apk.getPath(), PackageManager.GET_SIGNING_CERTIFICATES);
    PackageInfo installed = packages.getPackageInfo(context.getPackageName(), 0);
    if (fetched == null || !fetched.packageName.equals(context.getPackageName())
        || fetched.getLongVersionCode() <= installed.getLongVersionCode() || fetched.signingInfo == null) {
      return false;
    }
    Signature[] signers = fetched.signingInfo.getApkContentsSigners();
    if (signers == null || signers.length != 1) {
      return false;
    }
    byte[] sum = MessageDigest.getInstance("SHA-256").digest(signers[0].toByteArray());
    return Bytes.hex(sum).equals(manifestData(context).getString(MAKER));
  }

  private static File ownApp(Context context) {
    return new File(context.getCacheDir(), "own.apk");
  }

  /** Replaces this app by the same one with the icon of the player's iOS version. The end: see AppInstaller. */
  public static void installOwn(Context context, Consumer<String> end) {
    File own = ownApp(context);
    try {
      if (!Own.make(context, new File(context.getApplicationInfo().sourceDir), own)) {
        throw new IOException("icon");
      }
      AppInstaller.install(context, own, end);
    } catch (IOException | GeneralSecurityException | RuntimeException e) {
      Log.w("sasrt", "own app", e);
      end.accept(Words.say("That did not work: %s", e.getMessage()));
    } finally {
      own.delete();
    }
  }
}
