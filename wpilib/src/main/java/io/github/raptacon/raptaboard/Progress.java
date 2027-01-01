package io.github.raptacon.raptaboard;

/** What a check says each loop: what to do now, or how it went. Made with the methods below. */
public final class Progress {
  enum Kind {
    WAITING,
    ASKING,
    DONE
  }

  final Kind m_kind;
  final String m_message;
  final boolean m_passed;
  final String m_measured;
  final String m_reason;

  private Progress(Kind kind, String message, boolean passed, String measured, String reason) {
    m_kind = kind;
    m_message = message;
    m_passed = passed;
    m_measured = measured;
    m_reason = reason;
  }

  /**
   * It isn't decided yet.
   *
   * @param message what the operator should do now; empty if the step's title says it
   * @return the progress
   */
  public static Progress waiting(String message) {
    return new Progress(Kind.WAITING, message, false, "", "");
  }

  /**
   * The operator should answer the step's question now, before the check is finished. Keep saying this until {@link
   * Look#answered}. With no question on the step it counts as answered.
   *
   * @param message shown with the question, such as what the robot saw
   * @return the progress
   */
  public static Progress ask(String message) {
    return new Progress(Kind.ASKING, message, false, "", "");
  }

  /**
   * It worked.
   *
   * @param measured what was measured, for the log, such as {@code "moved 0.62 turns"}
   * @return the progress
   */
  public static Progress pass(String measured) {
    return new Progress(Kind.DONE, "", true, measured, "");
  }

  /**
   * It didn't work.
   *
   * @param measured what was measured, for the log
   * @param reason why it failed
   * @return the progress
   */
  public static Progress fail(String measured, String reason) {
    return new Progress(Kind.DONE, "", false, measured, reason);
  }
}
