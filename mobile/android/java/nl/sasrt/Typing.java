package nl.sasrt;

import android.app.Activity;
import android.text.InputType;
import android.view.ViewGroup;
import android.view.WindowManager;
import android.view.inputmethod.EditorInfo;
import android.view.inputmethod.InputMethodManager;
import android.widget.EditText;
import java.util.function.Consumer;
import nl.sasrt.common.SystemBars;
import nl.sasrt.menu.MenuView;

/**
 * Lets the player type something. The menu shows it, in the look of the game; what the keyboard types into is a text of
 * Android's own that is not seen.
 */
final class Typing {
  private final Activity activity;
  private final MenuView menu;
  private final InputMethodManager keyboard;
  private EditText text; // null when nothing is typed

  Typing(Activity activity, MenuView menu) {
    this.activity = activity;
    this.menu = menu;
    keyboard = activity.getSystemService(InputMethodManager.class);
    activity.getWindow().setSoftInputMode(WindowManager.LayoutParams.SOFT_INPUT_ADJUST_NOTHING);
  }

  /** Over the page: a title and what was there; go is done with what was typed. */
  void ask(String title, String now, int keyboardAction, String go, String cancel, Consumer<String> then) {
    ask(title, now, keyboardAction, new String[] {go, cancel}, then, null);
  }

  /** The same, with one more button between the two. The last button only closes it. */
  void ask(
      String title, String now, int keyboardAction, String[] buttons, Consumer<String> then, Runnable other) {
    stop();
    text = new EditText(activity);
    text.setSingleLine();
    text.setInputType(InputType.TYPE_CLASS_TEXT | InputType.TYPE_TEXT_FLAG_NO_SUGGESTIONS);
    text.setImeOptions(keyboardAction | EditorInfo.IME_FLAG_NO_EXTRACT_UI | EditorInfo.IME_FLAG_NO_FULLSCREEN);
    text.setText(now);
    text.setSelection(now.length());
    text.setAlpha(0);
    ((ViewGroup) menu.getParent()).addView(text, 0, new ViewGroup.LayoutParams(1, 1)); // (under the menu)
    EditText typed = text;
    Runnable done = () -> {
      stop();
      then.accept(typed.getText().toString());
    };
    Runnable[] actions = other == null ? new Runnable[] {done, this::stop} : new Runnable[] {done, () -> {
      stop();
      other.run();
    }, this::stop};
    menu.askToType(title, () -> typed.getText().toString(), this::showKeyboard, buttons, actions);
    text.setOnEditorActionListener((view, action, event) -> {
      menu.answer(0);
      return true;
    });
    text.requestFocus();
    text.post(this::showKeyboard);
  }

  private void showKeyboard() {
    if (text != null) {
      keyboard.showSoftInput(text, 0);
    }
  }

  private void stop() {
    if (text == null) {
      return;
    }
    keyboard.hideSoftInputFromWindow(text.getWindowToken(), 0);
    ((ViewGroup) text.getParent()).removeView(text);
    text = null;
    menu.requestFocus();
    SystemBars.hide(activity.getWindow());
  }
}
