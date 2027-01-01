package io.github.raptacon.raptaboard;

/** A mistake in a checklist. The message says what to change. */
public class ChecklistException extends IllegalArgumentException {
  private static final long serialVersionUID = 1;

  /**
   * Makes one.
   *
   * @param message what to change
   */
  public ChecklistException(String message) {
    super(message);
  }
}
