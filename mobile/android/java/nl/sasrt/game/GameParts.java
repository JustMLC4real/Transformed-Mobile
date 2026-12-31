package nl.sasrt.game;

import android.app.Activity;
import android.content.pm.PackageManager;
import java.io.File;
import java.io.FileOutputStream;
import java.io.IOException;
import java.io.InputStream;
import java.io.OutputStream;
import nl.sasrt.common.SafeFiles;
import nl.sasrt.files.PcVersion;

/**
 * The parts of the game that come with the app, unpacked for the native code: the translated game (Image), the list of
 * its functions' names, and the port's own shaders.
 */
final class GameParts {
  private static final String IMAGE = "game.so";
  private static final String MAP = "game.so.map";
  private static final String SHADERS = "own/shaders";
  private static final String[] OF_EARLIER_VERSIONS = {"game.macho", "game.macho.map"};

  /** Unpacks them once for each version of the app, and gives the file with the game's image. */
  static File unpack(Activity activity, File gameFolder) throws IOException, PackageManager.NameNotFoundException {
    File folder = activity.getFilesDir();
    File image = new File(folder, IMAGE);
    File stamp = new File(folder, "unpacked"); // its time is that of the app's last update
    long updated = activity.getPackageManager().getPackageInfo(activity.getPackageName(), 0).lastUpdateTime;
    if (stamp.lastModified() == updated && image.length() != 0) {
      return image;
    }
    for (String name : OF_EARLIER_VERSIONS) {
      new File(folder, name).delete();
    }
    image.delete(); // the one of an earlier version can't be written to
    Image.make(activity, new File(gameFolder, PcVersion.PROGRAM), image);
    image.setReadOnly(); // newer versions of Android only run code out of files that can't change
    File map = new File(folder, MAP);
    copyAsset(activity, MAP, map);
    File shaders = new File(folder, "shaders");
    shaders.mkdirs();
    for (String name : activity.getAssets().list(SHADERS)) {
      copyAsset(activity, SHADERS + "/" + name, new File(shaders, name));
    }
    SafeFiles.settle(image, map, shaders);
    new FileOutputStream(stamp).close();
    stamp.setLastModified(updated);
    return image;
  }

  private static void copyAsset(Activity activity, String name, File to) throws IOException {
    try (InputStream in = activity.getAssets().open(name); OutputStream out = new FileOutputStream(to)) {
      byte[] block = new byte[1 << 20];
      int count;
      while ((count = in.read(block)) > 0) {
        out.write(block, 0, count);
      }
    }
  }
}
