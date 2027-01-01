package io.github.raptacon.raptaboard;

/** A page, menu or value that can't be made as written. The message says what to change. */
public class PageException extends IllegalArgumentException {
  private static final long serialVersionUID = 1;

  /**
   * Makes one.
   *
   * @param message what to change
   */
  public PageException(String message) {
    super(message);
  }
}
