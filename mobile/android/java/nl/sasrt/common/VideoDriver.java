package nl.sasrt.common;

import android.content.Context;
import android.content.pm.PackageManager;

/** Which Vulkan the device's own graphics driver has. */
public final class VideoDriver {
  /** What the game's own renderer needs (host/justvk). As Vulkan writes its versions. */
  private static final int LEAST = 1 << 22 | 1 << 12;
  /** What DXVK needs, the other one: 1.3. */
  private static final int FOR_DXVK = 1 << 22 | 3 << 12;

  static {
    System.loadLibrary("sasrt");
  }

  private static int known = -1;

  private VideoDriver() {}

  private static native int askVersion();

  /** 0: it is not there, or it didn't tell. */
  private static synchronized int version() {
    if (known < 0) {
      known = askVersion();
    }
    return known;
  }

  /** What Android says is enough for a yes. For a no the driver itself is asked. */
  private static boolean has(Context context, int version) {
    return context.getPackageManager().hasSystemFeature(PackageManager.FEATURE_VULKAN_HARDWARE_VERSION, version)
        || version() >= version;
  }

  /** Null when the game can draw here; otherwise the version that is there, such as "1.0", or "" when there is none. */
  public static String tooOld(Context context) {
    if (has(context, LEAST)) {
      return null;
    }
    int version = version();
    if (version == 0) {
      boolean isThere = context.getPackageManager().hasSystemFeature(PackageManager.FEATURE_VULKAN_HARDWARE_VERSION);
      return isThere ? null : ""; // (null: not sure)
    }
    return (version >> 22) + "." + (version >> 12 & 0x3ff);
  }

  public static boolean canRunDxvk(Context context) {
    return has(context, FOR_DXVK);
  }
}
