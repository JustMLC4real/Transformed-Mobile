package nl.sasrt.install;

import android.app.PendingIntent;
import android.content.BroadcastReceiver;
import android.content.Context;
import android.content.Intent;
import android.content.IntentFilter;
import android.content.IntentSender;
import android.content.pm.PackageInstaller;
import android.os.Build;
import android.util.Log;
import java.io.File;
import java.io.FileInputStream;
import java.io.IOException;
import java.io.InputStream;
import java.io.OutputStream;
import java.util.function.Consumer;
import nl.sasrt.common.Words;

/**
 * Has Android replace this app by another package of it. Where Android can do that without asking the player (12 and
 * later) it does so at once. It closes the app.
 */
public final class AppInstaller {
  /** What the end of it is, besides a text that says what went wrong. */
  public static final String IS_ASKING = null;
  public static final String IS_THERE = "";

  private static final String STATUS = "nl.sasrt.UPDATE_STATUS";

  /** End gets IS_ASKING when Android asks the player, and then or at once IS_THERE or what went wrong. */
  static void install(Context context, File apk, Consumer<String> end) throws IOException {
    PackageInstaller installer = context.getPackageManager().getPackageInstaller();
    PackageInstaller.SessionParams wanted =
        new PackageInstaller.SessionParams(PackageInstaller.SessionParams.MODE_FULL_INSTALL);
    wanted.setAppPackageName(context.getPackageName());
    wanted.setSize(apk.length());
    if (Build.VERSION.SDK_INT >= Build.VERSION_CODES.S) {
      wanted.setRequireUserAction(PackageInstaller.SessionParams.USER_ACTION_NOT_REQUIRED);
    }
    int id = installer.createSession(wanted);
    listen(context, end);
    try (PackageInstaller.Session session = installer.openSession(id)) {
      write(apk, session);
      session.commit(answerTo(context, id));
    } catch (IOException | RuntimeException e) {
      try {
        installer.abandonSession(id);
      } catch (RuntimeException ignored) {
        // what went wrong first is what counts
      }
      throw e;
    }
  }

  private static void write(File apk, PackageInstaller.Session session) throws IOException {
    try (InputStream in = new FileInputStream(apk); OutputStream out = session.openWrite("app", 0, apk.length())) {
      byte[] block = new byte[1 << 16];
      int count;
      while ((count = in.read(block)) > 0) {
        out.write(block, 0, count);
      }
      session.fsync(out);
    }
  }

  private static IntentSender answerTo(Context context, int id) {
    Intent answer = new Intent(STATUS).setPackage(context.getPackageName());
    int mutable = Build.VERSION.SDK_INT >= 31 ? PendingIntent.FLAG_MUTABLE : 0; // Android writes the status in it
    return PendingIntent.getBroadcast(context, id, answer, PendingIntent.FLAG_UPDATE_CURRENT | mutable)
        .getIntentSender();
  }

  private static void listen(Context context, Consumer<String> end) {
    BroadcastReceiver receiver = new BroadcastReceiver() {
      @Override
      public void onReceive(Context ignored, Intent told) {
        int status = told.getIntExtra(PackageInstaller.EXTRA_STATUS, PackageInstaller.STATUS_FAILURE);
        if (status == PackageInstaller.STATUS_PENDING_USER_ACTION) {
          Intent question = told.getParcelableExtra(Intent.EXTRA_INTENT);
          if (question != null) {
            end.accept(IS_ASKING);
            context.startActivity(question.addFlags(Intent.FLAG_ACTIVITY_NEW_TASK));
          }
          return;
        }
        context.unregisterReceiver(this);
        if (status == PackageInstaller.STATUS_SUCCESS) {
          end.accept(IS_THERE);
        } else {
          Log.w("sasrt", "not installed: " + told.getStringExtra(PackageInstaller.EXTRA_STATUS_MESSAGE));
          end.accept(Words.say("The update was not installed."));
        }
      }
    };
    if (Build.VERSION.SDK_INT >= 33) {
      context.registerReceiver(receiver, new IntentFilter(STATUS), Context.RECEIVER_NOT_EXPORTED);
    } else {
      context.registerReceiver(receiver, new IntentFilter(STATUS));
    }
  }
}
