package nl.sasrt.game;

import android.app.Activity;
import android.content.Intent;
import android.os.Handler;
import android.os.Looper;
import java.util.function.Supplier;
import nl.sasrt.common.Words;

/**
 * Lets the player send a friend the lobby's code with any app of the phone, after choosing Invite in the lobby. The PC
 * version opens Steam's page for it there.
 */
final class Invitation {
  private static final int EVERY = 300; // ms

  private final Activity activity;
  private final Supplier<String> code; // "" until the player asks for it
  private final Handler handler = new Handler(Looper.getMainLooper());
  private final Runnable look = this::look;

  Invitation(Activity activity, Supplier<String> code) {
    this.activity = activity;
    this.code = code;
  }

  void start() {
    stop();
    handler.postDelayed(look, EVERY);
  }

  void stop() {
    handler.removeCallbacks(look);
  }

  private void look() {
    String wanted = code.get();
    if (wanted.isEmpty()) {
      start();
      return;
    }
    Intent message = new Intent(Intent.ACTION_SEND)
                         .setType("text/plain")
                         .putExtra(Intent.EXTRA_TEXT, Words.say("Race with me in Transformed Mobile! The code is %s", wanted));
    activity.startActivity(Intent.createChooser(message, null)); // (start() again once the player is back)
  }
}
