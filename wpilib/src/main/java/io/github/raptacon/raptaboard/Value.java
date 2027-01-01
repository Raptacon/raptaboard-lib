package io.github.raptacon.raptaboard;

import java.util.function.Supplier;

/**
 * A value that {@link Raptaboard#publish} sends on every update. It isn't the number itself: it says which topic has
 * it, for widgets.
 */
public final class Value {
  final String m_name;
  final Supplier<?> m_read;
  String m_unit = "";
  boolean m_unitSent;

  /** What its list is of, known from the first one with something in it. */
  Class<?> m_each;

  Value(String name, Supplier<?> read) {
    m_name = name;
    m_read = read;
  }

  /**
   * Sets a number's unit, for widgets to show and convert.
   *
   * @param unit the unit, such as {@code "rpm"}
   * @return this
   */
  public Value unit(String unit) {
    m_unit = unit;
    m_unitSent = false;
    return this;
  }

  /**
   * Where it goes on NetworkTables, such as {@code "/Telemetry/Shooter/speed"}.
   *
   * @return the topic's full path
   */
  public String topic() {
    return Values.ROOT + "/" + m_name;
  }

  @Override
  public String toString() {
    return topic();
  }
}
