package nl.sasrt.menu;

import android.graphics.Bitmap;
import android.graphics.BitmapFactory;
import android.graphics.Canvas;
import android.graphics.ColorMatrix;
import android.graphics.ColorMatrixColorFilter;
import android.graphics.Paint;
import java.io.File;
import java.io.IOException;
import java.util.HashMap;
import java.util.Map;
import nl.sasrt.settings.Options;
import nl.sasrt.settings.PadChoice;

/** The start screen's own pictures, out of the game's menus (Art). SlotMachine and Parts have theirs themselves. */
final class Pictures {
  final Bitmap background;
  final Bitmap logo;
  final Bitmap gear;
  final Bitmap card;
  final Bitmap flag;
  final Bitmap star;
  final Bitmap globe;
  final Bitmap ribbon;
  /** One for each level. The game has four: the lowest level has the one of Low, in dark grey. */
  final Bitmap[] medals = new Bitmap[Options.LEVELS.length];
  final Bitmap saveBack;
  final Bitmap saveRing;
  final Bitmap saveStar;
  final Bitmap saveDisk;
  /** A controller from the front and from above, and its buttons by the names that PadChoice has for them. */
  final Bitmap padFront;
  final Bitmap padTop;
  final Map<String, Bitmap> padButtons = new HashMap<>();

  Pictures(File folder) throws IOException {
    background = load(folder, "back");
    logo = load(folder, "logo");
    gear = load(folder, "gear");
    card = load(folder, "card");
    flag = load(folder, "flag");
    star = load(folder, "star");
    globe = load(folder, "globe");
    ribbon = load(folder, "ribbon");
    for (int i = Options.LOW; i < medals.length; i++) {
      medals[i] = load(folder, "medal" + (i - Options.LOW));
    }
    medals[Options.VERY_LOW] = inGrey(medals[Options.LOW]);
    saveBack = load(folder, "save_back");
    saveRing = load(folder, "save_ring");
    saveStar = load(folder, "save_star");
    saveDisk = load(folder, "save_disk");
    padFront = load(folder, "pad_front");
    padTop = load(folder, "pad_top");
    for (String name : PadChoice.PICTURES) {
      if (name != null) {
        padButtons.put(name, load(folder, name));
      }
    }
  }

  private static Bitmap inGrey(Bitmap picture) {
    ColorMatrix grey = new ColorMatrix();
    grey.setSaturation(0);
    ColorMatrix darker = new ColorMatrix();
    darker.setScale(.7f, .7f, .7f, 1);
    grey.postConcat(darker);
    Paint paint = new Paint();
    paint.setColorFilter(new ColorMatrixColorFilter(grey));
    Bitmap result = Bitmap.createBitmap(picture.getWidth(), picture.getHeight(), Bitmap.Config.ARGB_8888);
    new Canvas(result).drawBitmap(picture, 0, 0, paint);
    result.setHasMipMap(true);
    return result;
  }

  /** Reads a picture as it is, and ready to be drawn much smaller. */
  static Bitmap load(File folder, String name) throws IOException {
    BitmapFactory.Options asItIs = new BitmapFactory.Options();
    asItIs.inScaled = false;
    Bitmap picture = BitmapFactory.decodeFile(new File(folder, name + ".png").getPath(), asItIs);
    if (picture == null) {
      throw new IOException(name);
    }
    picture.setHasMipMap(true);
    return picture;
  }
}
