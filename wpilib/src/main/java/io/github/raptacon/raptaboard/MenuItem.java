package io.github.raptacon.raptaboard;

/**
 * What a menu shows. Made with {@link Widgets#chooser}, {@link Widgets#checkbox} or {@link Widgets#info}, for {@link
 * Raptaboard#menu}.
 */
public final class MenuItem {
  final String m_kind;
  final String m_topic;
  String m_hint = "";
  int m_row = 3;
  boolean m_warn;

  MenuItem(String kind, String topic) {
    m_kind = kind;
    m_topic = Widgets.checkTopic(topic);
  }

  /**
   * Says more about it, shown when the mouse is on it.
   *
   * @param hint the text, 200 characters at most
   * @return this
   */
  public MenuItem hint(String hint) {
    m_hint = hint;
    return this;
  }

  /**
   * Chooses its row.
   *
   * @param row 3, the robot's own row, or one of raptaboard's: 1, before the connection, or 2, after the lock and the
   *     bell
   * @return this
   */
  public MenuItem row(int row) {
    m_row = row;
    return this;
  }

  /**
   * Draws it in orange, as something to look at.
   *
   * @param warn whether to
   * @return this
   */
  public MenuItem warn(boolean warn) {
    m_warn = warn;
    return this;
  }
}
