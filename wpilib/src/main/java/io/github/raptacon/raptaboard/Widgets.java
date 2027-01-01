package io.github.raptacon.raptaboard;

import java.util.ArrayList;
import java.util.Arrays;
import java.util.LinkedHashMap;
import java.util.List;
import java.util.Map;

/**
 * The widgets, Stream Deck keys and menu items that raptaboard has: one short method for each common one, and {@link
 * #widget(String, String)} for any other. Import them all with {@code import static
 * io.github.raptacon.raptaboard.Widgets.*;}.
 *
 * <p>A topic is a full path, such as {@code "/Telemetry/Flywheel/rpm"}. Where a number is shown, it can also be what
 * {@link Raptaboard#publish} returned.
 */
public final class Widgets {
  private Widgets() {}

  static String checkTopic(String topic) {
    if (!topic.startsWith("/") || topic.replace("/", "").isEmpty()) {
      throw new PageException(
          "Topic \"" + topic + "\" must be a full path, such as \"/Telemetry/Flywheel/rpm\".");
    }
    return topic;
  }

  private static String titleOf(String topic) {
    var parts = new ArrayList<>(Arrays.stream(topic.split("/")).filter(p -> !p.isEmpty()).toList());
    // A chooser's pick is one step down, in "tune" or "value".
    if (parts.size() > 1 && List.of("tune", "value").contains(parts.getLast())) {
      parts.removeLast();
    }
    return parts.getLast();
  }

  /**
   * Any raptaboard widget that shows a topic, by its name. Its settings go with {@link Widget#setting}.
   *
   * @param kind its name, such as {@code "Battery"}, or {@code "plugin:<name>"}
   * @param topic the full path of the topic or table it shows
   * @return the widget
   * @throws PageException if raptaboard has no such widget
   */
  public static Widget widget(String kind, String topic) {
    Catalog.checkKind(kind);
    if (!Catalog.needsTopic(kind)) {
      throw new PageException(kind + " doesn't show a topic.");
    }
    return new Widget(kind, titleOf(checkTopic(topic))).put("topic", topic).put("period", 0.06);
  }

  /**
   * Any raptaboard widget that shows no topic, by its name.
   *
   * @param kind its name
   * @return the widget
   * @throws PageException if raptaboard has no such widget, or it needs a topic
   */
  public static Widget widget(String kind) {
    Catalog.checkKind(kind);
    if (Catalog.needsTopic(kind)) {
      throw new PageException(kind + " needs a topic.");
    }
    return new Widget(kind, kind);
  }

  private static Widget of(String kind, String topic, String type) {
    return widget(kind, topic).put("data_type", type);
  }

  /**
   * Fixed text, such as a heading or an instruction. It shows no topic.
   *
   * @param words the text, drawn as large as fits
   * @return the widget
   */
  public static Widget label(String words) {
    return widget("Label").title(words);
  }

  /**
   * A topic's value as text: a string, a number or a boolean.
   *
   * @param topic the topic
   * @return the widget
   */
  public static Widget text(String topic) {
    return widget("Text Display", topic);
  }

  /**
   * A value as text.
   *
   * @param value the value
   * @return the widget
   */
  public static Widget text(Value value) {
    return text(value.topic());
  }

  /**
   * A number as text.
   *
   * @param topic the topic, a number
   * @param decimals how many digits after the point
   * @return the widget
   */
  public static Widget number(String topic, int decimals) {
    return of("Text Display", topic, "double").put("decimal_places", decimals);
  }

  /**
   * A number as text.
   *
   * @param value the value, a number
   * @param decimals how many digits after the point
   * @return the widget
   */
  public static Widget number(Value value, int decimals) {
    return number(value.topic(), decimals);
  }

  /**
   * A number as text, with its unit after it.
   *
   * @param topic the topic, a number
   * @param decimals how many digits after the point
   * @param unit the topic's own unit, such as {@code "rad"}
   * @return the widget
   */
  public static Widget number(String topic, int decimals, String unit) {
    return number(topic, decimals).put("unit", unit).put("show_unit", true);
  }

  /**
   * A number as text, in another unit than it has.
   *
   * @param topic the topic, a number
   * @param decimals how many digits after the point
   * @param unit the topic's own unit, such as {@code "rad"}
   * @param showIn the unit to show it in, such as {@code "deg"}
   * @return the widget
   */
  public static Widget number(String topic, int decimals, String unit, String showIn) {
    var convert = new LinkedHashMap<String, Object>();
    convert.put("from", unit);
    convert.put("to", showIn);
    return number(topic, decimals, unit).put("convert", convert);
  }

  /**
   * Rows and columns, for results such as every module's offset.
   *
   * @param topic text as CSV, whose first line names the columns; for an array of structs, set its {@link
   *     Widget#dataType}, such as {@code "struct:Pose2d[]"}
   * @return the widget
   */
  public static Widget table(String topic) {
    return of("Table", topic, "string");
  }

  /**
   * A box that is green while a boolean is true and red while it's false.
   *
   * @param topic the topic, a boolean
   * @return the widget
   */
  public static Widget light(String topic) {
    return of("Boolean Box", topic, "boolean");
  }

  /**
   * A box that is green while a boolean is true and red while it's false.
   *
   * @param value the value, a boolean
   * @return the widget
   */
  public static Widget light(Value value) {
    return light(value.topic());
  }

  /**
   * An on/off switch for a boolean the robot reads.
   *
   * @param topic the topic, a boolean
   * @return the widget
   */
  public static Widget toggleSwitch(String topic) {
    return of("Toggle Switch", topic, "boolean");
  }

  /**
   * A button that turns a boolean on and off.
   *
   * @param topic the topic, a boolean
   * @return the widget
   */
  public static Widget toggleButton(String topic) {
    return of("Toggle Button", topic, "boolean");
  }

  private static Widget ranged(String kind, String topic, double low, double high) {
    if (!(low < high)) {
      throw new PageException(
          kind + ": the low end (" + low + ") must be less than the high end (" + high + ").");
    }
    return of(kind, topic, "double").put("min_value", low).put("max_value", high);
  }

  /**
   * A slider that sets a number.
   *
   * @param topic the topic to set; a tunable's is {@code /Tunables/<its name>}
   * @param low the value at the left end
   * @param high the value at the right end
   * @return the widget
   */
  public static Widget slider(String topic, double low, double high) {
    return ranged("Number Slider", topic, low, high);
  }

  /**
   * A round gauge.
   *
   * @param topic the topic, a number
   * @param low the value at the start of the dial
   * @param high the value at the end of the dial
   * @return the widget
   */
  public static Widget gauge(String topic, double low, double high) {
    return ranged("Radial Gauge", topic, low, high);
  }

  /**
   * A round gauge.
   *
   * @param value the value, a number
   * @param low the value at the start of the dial
   * @param high the value at the end of the dial
   * @return the widget
   */
  public static Widget gauge(Value value, double low, double high) {
    return gauge(value.topic(), low, high);
  }

  /**
   * A dial with a robot on it that turns to face an angle, with 0 straight up. It shows 0 to 360 degrees, so a full turn
   * reads 0 again. WPILib's angles count counterclockwise; for a gyro that counts clockwise, set {@code
   * "counter_clockwise_positive"} to false.
   *
   * @param topic the topic, a number of degrees
   * @return the widget
   */
  public static Widget heading(String topic) {
    return of("Gyro", topic, "double").put("counter_clockwise_positive", true);
  }

  /**
   * A dial with a robot on it that turns to face an angle, with 0 straight up.
   *
   * @param value the value, a number of degrees
   * @return the widget
   */
  public static Widget heading(Value value) {
    return heading(value.topic());
  }

  /**
   * One line on a {@link #graph(String, Line...)}, named after its topic.
   *
   * @param topic the topic, a number
   * @return the line
   */
  public static Line line(String topic) {
    return new Line(topic, "");
  }

  /**
   * One line on a {@link #graph(String, Line...)}.
   *
   * @param topic the topic, a number
   * @param name its name in the graph's legend
   * @return the line
   */
  public static Line line(String topic, String name) {
    return new Line(topic, name);
  }

  /**
   * One line on a {@link #graph(String, Line...)}.
   *
   * @param value the value, a number
   * @param name its name in the graph's legend
   * @return the line
   */
  public static Line line(Value value, String name) {
    return line(value.topic(), name);
  }

  /**
   * A graph over time of one topic or more. To choose how many seconds it shows, set {@code "time_displayed"}; for the
   * first line's color, {@code "color"}.
   *
   * @param topic the first topic, a number; raptaboard names its line after it
   * @param others more lines, from {@link #line(String, String)}
   * @return the widget
   */
  public static Widget graph(String topic, Line... others) {
    var graph = of("Graph", topic, "double");
    if (others.length > 0) {
      graph.put("series", Arrays.stream(others).map(Widgets::series).toList());
    }
    return graph;
  }

  /**
   * A graph over time of one value or more.
   *
   * @param value the first value, a number
   * @param others more lines, from {@link #line(String, String)}
   * @return the widget
   */
  public static Widget graph(Value value, Line... others) {
    return graph(value.topic(), others);
  }

  private static Map<String, Object> series(Line line) {
    var series = new LinkedHashMap<String, Object>();
    series.put("topic", line.m_topic);
    series.put("data_type", "double");
    if (!line.m_name.isEmpty()) {
      series.put("name", line.m_name);
    }
    if (line.m_color != null) {
      series.put("color", line.m_color);
    }
    return series;
  }

  /**
   * A PID controller's gains, setpoint, measurement and graph. To let the page change them, set {@code "allow_control"}
   * to true.
   *
   * @param table the controller's table, such as {@code "/Tunables/Flywheel/pid"}
   * @return the widget
   */
  public static Widget pid(String table) {
    return widget("PIDController", table).put("allow_control", false);
  }

  /**
   * A command and whether it's running. To let a click start and stop it, set {@code "allow_control"} to true.
   *
   * @param table the command's table, such as {@code "/Tunables/Intake/Run"}
   * @return the widget
   */
  public static Widget command(String table) {
    return widget("Command", table).put("allow_control", false);
  }

  /**
   * A camera's picture.
   *
   * @param name the camera's name, such as {@code "Front Camera"}
   * @return the widget
   */
  public static Widget camera(String name) {
    return widget("Camera Stream", "/CameraPublisher/" + name);
  }

  /**
   * The field, with the robot on it.
   *
   * @param topic the robot's pose (a {@code Pose2d} or {@code Pose3d}), or a {@code Field2d} table
   * @return the widget
   */
  public static Widget field(String topic) {
    return widget("Field", topic);
  }

  /**
   * The field, with the robot on it.
   *
   * @param value the robot's pose
   * @return the widget
   */
  public static Widget field(Value value) {
    return field(value.topic());
  }

  // Stream Deck keys. A key only sets a value on the robot; robot code decides what to do with it.

  /**
   * One of the values that {@link #choices} can set.
   *
   * @param name the key's text
   * @param value what it writes: a number, text or a boolean
   */
  public record Choice(String name, Object value) {}

  /**
   * One of the values for {@link #choices}.
   *
   * @param name the key's text
   * @param value what it writes: a number, text or a boolean
   * @return the choice
   */
  public static Choice choice(String name, Object value) {
    return new Choice(name, value);
  }

  private static Widget key(String name, String kind, String topic, Map<String, Object> details) {
    return action(label(name), kind, topic, details);
  }

  private static Widget action(Widget key, String kind, String topic, Map<String, Object> details) {
    var action = new LinkedHashMap<String, Object>();
    action.put("kind", kind);
    action.put("topic", checkTopic(topic));
    action.putAll(details);
    return key.put("deck_action", action);
  }

  private static Object keyValue(Object value) {
    if (value instanceof Number || value instanceof Boolean || value instanceof String) {
      return value;
    }
    throw new PageException("A key writes a number, text or a boolean, not " + value + ".");
  }

  /**
   * One key per choice, lit while the topic holds its value.
   *
   * @param topic the topic the keys set
   * @param values the choices, such as {@code choice("Off", 0), choice("Fast", 4000)}
   * @return the keys
   */
  public static Keys choices(String topic, Choice... values) {
    if (values.length == 0) {
      throw new PageException("choices needs at least one value.");
    }
    var keys =
        Arrays.stream(values)
            .map(each -> key(each.name(), "radio", topic, Map.of("value", keyValue(each.value()))))
            .toList();
    return () -> keys;
  }

  /**
   * A key that writes one value.
   *
   * @param topic the topic to set
   * @param value what a press writes: a number, text or a boolean
   * @param name the key's text
   * @return the key
   */
  public static Widget setKey(String topic, Object value, String name) {
    return key(name, "set", topic, Map.of("value", keyValue(value)));
  }

  /**
   * A key that adds to a number. Its text is the amount, such as +100; {@link Widget#title} changes it.
   *
   * @param topic the topic to change
   * @param by how much a press adds; less than 0 takes away
   * @return the key
   */
  public static Widget step(String topic, double by) {
    return step(topic, by, Double.NEGATIVE_INFINITY, Double.POSITIVE_INFINITY);
  }

  /**
   * A key that adds to a number, within limits.
   *
   * @param topic the topic to change
   * @param by how much a press adds; less than 0 takes away
   * @param low it never goes below this
   * @param high it never goes above this
   * @return the key
   */
  public static Widget step(String topic, double by, double low, double high) {
    if (by == 0) {
      throw new PageException("step: a press must change the value, so \"by\" can't be 0.");
    }
    var details = new LinkedHashMap<String, Object>();
    details.put("by", by);
    if (low != Double.NEGATIVE_INFINITY) {
      details.put("min", low);
    }
    if (high != Double.POSITIVE_INFINITY) {
      details.put("max", high);
    }
    return key((by > 0 ? "+" : "") + Texts.number(by), "step", topic, details);
  }

  /**
   * A key that turns a boolean on and off, and shows which it is.
   *
   * @param topic the boolean topic
   * @return the key
   */
  public static Widget toggleKey(String topic) {
    return action(light(topic), "toggle", topic, Map.of());
  }

  /**
   * A key that makes a boolean true while it's held.
   *
   * <p>Letting go writes false, but that message can be lost if the connection drops. Don't run a motor from this
   * alone: robot code must also stop it when the dashboard disconnects.
   *
   * @param topic the boolean topic
   * @return the key
   */
  public static Widget holdKey(String topic) {
    return action(light(topic), "momentary", topic, Map.of());
  }

  // Menus, for Raptaboard.menu.

  /**
   * A menu of a chooser's names, to pick one. It's orange until the robot has the pick.
   *
   * @param topic the chooser's topic, such as {@code /Tunables/Auto mode} for a {@code Selectable} published as {@code
   *     Auto mode}
   * @return the item, for {@link Raptaboard#menu}
   */
  public static MenuItem chooser(String topic) {
    return new MenuItem("choices", checkTopic(topic).replaceAll("/+$", ""));
  }

  /**
   * A checkbox for a boolean the dashboard may change.
   *
   * @param topic the boolean's topic, such as {@code /Tunables/Log extra}
   * @return the item, for {@link Raptaboard#menu}
   */
  public static MenuItem checkbox(String topic) {
    return new MenuItem("checkbox", topic);
  }

  /**
   * A value to read: text, a number or a boolean.
   *
   * @param topic the value's topic, such as {@code /Telemetry/Code/version}
   * @return the item, for {@link Raptaboard#menu}
   */
  public static MenuItem info(String topic) {
    return new MenuItem("info", topic);
  }

  /**
   * A value to read.
   *
   * @param value the value
   * @return the item, for {@link Raptaboard#menu}
   */
  public static MenuItem info(Value value) {
    return info(value.topic());
  }
}
