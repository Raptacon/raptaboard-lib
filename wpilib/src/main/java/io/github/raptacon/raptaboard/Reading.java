package io.github.raptacon.raptaboard;

import java.util.function.BooleanSupplier;
import java.util.function.DoubleSupplier;

/** What a check reads, for the dashboard to show on its step: a number, or a light with words. */
public final class Reading {
  final String m_title;
  final String m_on;
  final String m_off;
  final String m_unit;
  final DoubleSupplier m_number;
  final BooleanSupplier m_light;

  private Reading(
      String title, String on, String off, String unit, DoubleSupplier number, BooleanSupplier light) {
    m_title = title;
    m_on = on;
    m_off = off;
    m_unit = unit;
    m_number = number;
    m_light = light;
  }

  /**
   * A number.
   *
   * @param title the widget's title
   * @param read reads it
   * @param unit its unit, or empty
   * @return the reading
   */
  public static Reading number(String title, DoubleSupplier read, String unit) {
    return new Reading(title, "", "", unit, read, null);
  }

  /**
   * A light that's on or off.
   *
   * @param title the widget's title
   * @param read reads it
   * @param on what true is called, such as {@code "broken"}
   * @param off what false is called
   * @return the reading
   */
  public static Reading light(String title, BooleanSupplier read, String on, String off) {
    return new Reading(title, on, off, "", null, read);
  }

  /** What a number reads now, as text with its unit. Empty for a light. */
  String amount() {
    return m_number == null ? "" : Texts.amount(m_number.getAsDouble(), m_unit);
  }

  /** The widget for it: a light with its words, or a number. */
  Widget widget(String topic) {
    if (m_number != null) {
      var number = m_unit.isEmpty() ? Widgets.number(topic, 2) : Widgets.number(topic, 2, m_unit);
      return number.title(m_title).size(2, 1).put("font_size", 32.0);
    }
    // Neither green nor red: whether broken is right depends on the step.
    return Widgets.light(topic)
        .title(m_title)
        .size(2, 1)
        .put("show_text", true)
        .put("true_text", m_on)
        .put("false_text", m_off)
        .put("true_color", "#FFB300")
        .put("false_color", "#424242")
        .put("true_text_color", "#000000")
        .put("false_text_color", "#FFFFFF")
        .put("font_size", 32.0);
  }
}
