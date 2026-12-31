package nl.sasrt.menu;

/** A question to the player over the page, or something to tell. The last button is also what going back means. */
public final class Question {
  final String title;
  final String text;
  final String[] buttons;
  /** What the buttons do; those without one only close it. */
  private final Runnable[] actions;

  Question(String title, String text, String[] buttons, Runnable[] actions) {
    this.title = title;
    this.text = text;
    this.buttons = buttons;
    this.actions = actions;
  }

  void doAnswer(int button) {
    if (button < actions.length && actions[button] != null) {
      actions[button].run();
    }
  }
}
