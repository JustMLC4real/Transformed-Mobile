package nl.sasrt.menu;

import android.graphics.RectF;
import java.util.function.DoubleConsumer;
import java.util.function.IntConsumer;
import nl.sasrt.sound.Sound;

/** Something on a page that can be pressed. */
final class MenuItem {
  final RectF area = new RectF();
  /** Its place among the page's items. */
  final int index;
  /** What it does, for the line at the bottom. */
  final String help;
  /** Null: this one makes no sound. */
  String sound = Sound.SELECT;
  /** What a press does; null for a setting with values. */
  final Runnable action;

  // ---- for a setting
  /** Goes one value back (-1) or further (1). */
  IntConsumer step;
  /** Where its arrows are: back between the first two, further from the last on. */
  float lowerFrom;
  float lowerUntil;
  float higherFrom;
  /** For one with a slider: goes to a part (0 to 1) of it. */
  DoubleConsumer slide;
  /** When the finger lets go of the slider. */
  Runnable slid;
  float slideFrom;
  float slideTo;
  /** Whether a pad passes over it, as it has another way to do the same. */
  boolean isForFingers;
  /** Whether it lies in the list that scrolls. */
  boolean isInList;
  /** Whether it belongs to the panel of a page, which a pad enters with a press and leaves by going back. */
  boolean isInPanel;

  MenuItem(int index, String help, Runnable action) {
    this.index = index;
    this.help = help;
    this.action = action;
  }

  /** Whether a finger there has hold of its slider. */
  boolean isOnSlider(float x) {
    return slide != null && x > slideFrom - 24 && x < slideTo + 24;
  }

  void slideAt(float x) {
    slide.accept(Math.max(0, Math.min(1, (x - slideFrom) / (slideTo - slideFrom))));
  }

  void press() {
    if (sound != null) {
      Sound.make(sound);
    }
    action.run();
  }
}
