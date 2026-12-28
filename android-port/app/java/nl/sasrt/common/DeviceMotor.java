package nl.sasrt.common;

import android.content.Context;
import android.media.AudioAttributes;
import android.os.Build;
import android.os.VibrationAttributes;
import android.os.VibrationEffect;
import android.os.Vibrator;

/** What the phone itself shakes with, for who plays by touch. Tablets often have nothing for it. */
public final class DeviceMotor {
  private static final int TRIAL_STRENGTH = 160; // of 255
  private static final int TRIAL_TIME = 250; // milliseconds
  /** A motor that is only on or off is on from this strength: the game's lighter shakes would be far too strong. */
  private static final int ON_FROM = 90;

  private final Vibrator motor;
  private final boolean hasStrengths;

  public DeviceMotor(Context context) {
    motor = context.getSystemService(Vibrator.class);
    hasStrengths = motor != null && motor.hasAmplitudeControl();
  }

  public boolean isThere() {
    return motor != null && motor.hasVibrator();
  }

  /** For a moment, as strong as chosen (a percentage). */
  public void tryOut(int percent) {
    shake(Math.min(255, TRIAL_STRENGTH * percent / 100), TRIAL_TIME);
  }

  /** From now on, for at most this many milliseconds; strength: 0 to 255. */
  public void shake(int strength, int longest) {
    if (!isThere()) {
      return;
    }
    if (strength == 0 || !hasStrengths && strength < ON_FROM) {
      motor.cancel();
      return;
    }
    VibrationEffect effect =
        VibrationEffect.createOneShot(longest, hasStrengths ? strength : VibrationEffect.DEFAULT_AMPLITUDE);
    if (Build.VERSION.SDK_INT >= 33) {
      motor.vibrate(effect, VibrationAttributes.createForUsage(VibrationAttributes.USAGE_MEDIA));
    } else {
      motor.vibrate(effect, new AudioAttributes.Builder().setUsage(AudioAttributes.USAGE_GAME).build());
    }
  }
}
