package nl.sasrt.common;

import android.os.Build;
import android.os.CombinedVibration;
import android.os.VibrationEffect;
import android.os.Vibrator;
import android.os.VibratorManager;
import android.view.InputDevice;

/** What a controller shakes with. Android doesn't know the motors of every controller; then it has none here. */
public final class PadMotors {
  private static final int TRIAL_STRENGTH = 127; // of 255
  private static final int TRIAL_TIME = 600; // milliseconds

  private PadMotors() {
  }

  public static int count(InputDevice device) {
    if (Build.VERSION.SDK_INT >= 31) {
      return device.getVibratorManager().getVibratorIds().length;
    }
    return device.getVibrator().hasVibrator() ? 1 : 0;
  }

  /** Lets every controller that can shake for a moment, as strong as chosen (a percentage: Options.shakeStrength). */
  public static void tryOut(int percent) {
    for (int number : InputDevice.getDeviceIds()) {
      InputDevice device = InputDevice.getDevice(number);
      if (device != null && !device.isVirtual() && device.supportsSource(InputDevice.SOURCE_GAMEPAD) && count(device) > 0) {
        tryOut(device, percent);
      }
    }
  }

  public static void tryOut(InputDevice device, int percent) {
    int strength = Math.min(255, TRIAL_STRENGTH * percent / 100);
    shake(device, strength, strength, TRIAL_TIME);
  }

  /** heavy, light: how strong its motors go from now on, 0 to 255, for at most this many milliseconds. */
  public static void shake(InputDevice device, int heavy, int light, int longest) {
    if (Build.VERSION.SDK_INT >= 31) {
      VibratorManager motors = device.getVibratorManager();
      int[] ids = motors.getVibratorIds(); // the heavy one first
      if (ids.length >= 2) {
        if (heavy == 0 && light == 0) {
          motors.cancel();
          return;
        }
        CombinedVibration.ParallelCombination both = CombinedVibration.startParallel();
        if (heavy > 0) {
          both.addVibrator(ids[0], VibrationEffect.createOneShot(longest, heavy));
        }
        if (light > 0) {
          both.addVibrator(ids[1], VibrationEffect.createOneShot(longest, light));
        }
        motors.vibrate(both.combine());
        return;
      }
    }
    Vibrator motor = device.getVibrator();
    int strength = Math.max(heavy, light);
    if (strength == 0) {
      motor.cancel();
    } else if (motor.hasVibrator()) {
      motor.vibrate(VibrationEffect.createOneShot(longest, strength));
    }
  }
}
