package io.github.raptacon.raptaboard;

/** One line on a graph. Made with {@link Widgets#line(String)}. */
public final class Line {
  final String m_topic;
  final String m_name;
  Object m_color;

  Line(String topic, String name) {
    m_topic = Widgets.checkTopic(topic);
    m_name = name;
  }

  /**
   * Sets its color.
   *
   * @param color the color, such as {@code "#FF8800"}
   * @return this
   */
  public Line color(String color) {
    m_color = Widget.color(color);
    return this;
  }
}
