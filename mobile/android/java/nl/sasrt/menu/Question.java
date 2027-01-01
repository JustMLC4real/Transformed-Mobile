package nl.sasrt.menu;

import java.util.function.Supplier;

/** A question to the player over the page, or something to tell. The last button is also what going back means. */
public final class Question {
  final String title;
  final String text;
  final String[] buttons;
  /** What the buttons do; those without one only close it. */
  private final Runnable[] actions;

  /** What the player typed so far, when the question is to type something; else null. */
  Supplier<String> typed;
  /** Does a press on what was typed: the keyboard may be gone. */
  Runnable typeOn;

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
