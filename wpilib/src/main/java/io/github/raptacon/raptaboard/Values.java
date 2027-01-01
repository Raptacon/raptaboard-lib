package io.github.raptacon.raptaboard;

import java.util.Collection;
import java.util.LinkedHashMap;
import java.util.Map;
import java.util.function.Supplier;
import org.wpilib.telemetry.Telemetry;

/** Every function given to {@link Raptaboard#publish}. Their values go through WPILib's own telemetry. */
final class Values {
  /** Where WPILib's telemetry puts everything. */
  static final String ROOT = "/Telemetry";

  private final Failures m_failures;
  private final Map<String, Value> m_all = new LinkedHashMap<>();

  Values(Failures failures) {
    m_failures = failures;
  }

  Value add(String name, Supplier<?> read) {
    var plain = name.replaceAll("^/+|/+$", "");
    if (plain.isEmpty() || ("/" + plain.split("/")[0]).equals(ROOT)) {
      throw new PageException(
          "publish: \"" + name + "\" has to be a name such as \"Shooter/speed\". It goes under " + ROOT + ".");
    }
    if (m_all.containsKey(plain)) {
      throw new PageException("publish: there is already a value named \"" + name + "\".");
    }
    var value = new Value(plain, read);
    m_all.put(plain, value);
    return value;
  }

  /** Calls every function, and sends what it returns. */
  void update() {
    for (var value : m_all.values()) {
      var about = "value " + value.m_name;
      try {
        send(value, value.m_read.get());
        m_failures.clear(about);
      } catch (Exception e) {
        if (m_failures.strict()) {
          throw new IllegalStateException(
              "The function given to publish(\"" + value.m_name + "\", ...) fails", e);
        }
        // Tried again every loop, as a sensor can come back.
        m_failures.tell(about, "Value \"" + value.m_name + "\" fails: " + Failures.words(e));
      }
    }
  }

  private static void send(Value about, Object value) {
    var name = about.m_name;
    switch (value) {
      case null -> throw new IllegalStateException("it returned null");
      case Boolean bool -> Telemetry.log(name, bool.booleanValue());
      case String text -> Telemetry.log(name, text);
      case Number number -> {
        // Always a double: a topic keeps its first type, and would drop every decimal after a whole number.
        Telemetry.log(name, number.doubleValue());
        if (!about.m_unitSent && !about.m_unit.isEmpty()) {
          Telemetry.setProperty(name, "unit", Json.write(about.m_unit)); // It takes only JSON.
          about.m_unitSent = true;
        }
      }
      case Enum<?> choice -> Telemetry.log(name, choice.name());
      case Collection<?> list -> {
        if (!list.isEmpty()) {
          about.m_each = list.iterator().next().getClass();
        }
        if (about.m_each != null) {
          Telemetry.log(name, list, about.m_each);
        }
      }
      case boolean[] array -> Telemetry.log(name, array);
      case int[] array -> Telemetry.log(name, array);
      case long[] array -> Telemetry.log(name, array);
      case float[] array -> Telemetry.log(name, array);
      case double[] array -> Telemetry.log(name, array);
      case String[] array -> Telemetry.log(name, array);
      case Object[] array -> Telemetry.log(name, array);
      default -> Telemetry.log(name, value);
    }
  }
}
