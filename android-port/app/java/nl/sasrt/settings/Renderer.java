package nl.sasrt.settings;

import android.content.Context;
import nl.sasrt.common.VideoDriver;
import nl.sasrt.files.PlayerDriver;

/**
 * What turns the game's drawing into Vulkan (host/d3d9/d3d9.cpp): JustVK, which was made for this game, or DXVK, which
 * was used before it and stays to choose.
 */
public final class Renderer {
  /** For the game: DXVK draws. Without it JustVK does. */
  public static final String DXVK = "SASRT_RENDERER=dxvk";
  private static final String DXVK_KEY = "dxvk";

  private Renderer() {}

  /** Whether there is a choice: DXVK needs a newer Vulkan. A driver that the player brought has that. */
  public static boolean canBeDxvk(Context context) {
    return new PlayerDriver(context).isUsed() || VideoDriver.canRunDxvk(context);
  }

  public static boolean isDxvk(Context context) {
    return Options.store(context).getBoolean(DXVK_KEY, false) && canBeDxvk(context);
  }

  static void setDxvk(Context context, boolean on) {
    Options.store(context).edit().putBoolean(DXVK_KEY, on).apply();
  }

  /** For the game; ends with a space when there is anything. */
  public static String environment(Context context) {
    return isDxvk(context) ? DXVK + " " : "";
  }
}
