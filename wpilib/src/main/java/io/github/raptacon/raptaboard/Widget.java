package io.github.raptacon.raptaboard;

import java.util.LinkedHashMap;
import java.util.List;
import java.util.Map;
import java.util.regex.Pattern;

/**
 * One widget on a page or a checklist's step, or one Stream Deck key. {@link Widgets} makes them, and the methods here
 * change how they look:
 *
 * <pre>{@code
 * page.row(gauge(speed, 0, 6000).title("Speed").size(3, 3));
 * }</pre>
 */
public final class Widget implements Keys {
  private static final Pattern COLOR = Pattern.compile("#[0-9a-fA-F]{6}");

  /**
   * How big each widget starts on a page, {columns, rows} in grid cells. Any other is 1 by 1. They're the same in every
   * language: conformance/output.json has them.
   */
  private static final Map<String, double[]> SIZES =
      Map.ofEntries(
          Map.entry("Graph", new double[] {4, 3}),
          Map.entry("Radial Gauge", new double[] {2, 2}),
          Map.entry("Number Slider", new double[] {3, 1}),
          Map.entry("PIDController", new double[] {4, 2}),
          Map.entry("Command", new double[] {2, 1}),
          Map.entry("Camera Stream", new double[] {4, 3}),
          Map.entry("Field", new double[] {6, 3}),
          Map.entry("Alerts", new double[] {4, 2}),
          Map.entry("Driver Station", new double[] {3, 2}),
          Map.entry("SwerveDrive", new double[] {3, 3}),
          Map.entry("Mechanism2d", new double[] {3, 3}),
          Map.entry("Table", new double[] {4, 2}),
          Map.entry("Text Display", new double[] {2, 1}),
          Map.entry("Label", new double[] {2, 1}));

  /** raptaboard's name for it. */
  final String m_kind;

  /** Its settings, as a layout file has them. */
  final Map<String, Object> m_settings;

  /** The widgets in a Group or List Layout from a file, as it has them. Null for any other widget. */
  final List<?> m_children;

  String m_title;
  double[] m_size;
  double[] m_at;
  boolean m_optional;

  Widget(String kind, String title, Map<String, Object> settings, List<?> children) {
    m_kind = kind;
    m_title = title;
    m_settings = new LinkedHashMap<>(settings);
    m_children = children;
  }

  Widget(String kind, String title) {
    this(kind, title, Map.of(), null);
  }

  /** A copy, so that changing one that's on a page already does nothing to the page. */
  Widget copy() {
    var copy = new Widget(m_kind, m_title, m_settings, m_children);
    copy.m_size = m_size;
    copy.m_at = m_at;
    copy.m_optional = m_optional;
    return copy;
  }

  /**
   * Sets the text above it. Left out, it's the last part of the topic.
   *
   * @param title the text
   * @return this
   */
  public Widget title(String title) {
    m_title = title;
    return this;
  }

  /**
   * Sets its size. Left out, each widget has its own, and a Stream Deck key is one key.
   *
   * @param columns how wide, in grid cells or Stream Deck keys
   * @param rows how high
   * @return this
   */
  public Widget size(double columns, double rows) {
    if (!(columns > 0 && rows > 0)) {
      throw new PageException(
          m_kind + ": size " + columns + " by " + rows + " must be more than 0 each way.");
    }
    m_size = new double[] {columns, rows};
    return this;
  }

  /**
   * Places it by hand, instead of in order.
   *
   * @param column its left side, counted from 0
   * @param row its top, counted from 0
   * @return this
   */
  public Widget at(double column, double row) {
    if (!(column >= 0 && row >= 0)) {
      throw new PageException(m_kind + ": at " + column + ", " + row + " can't be less than 0.");
    }
    m_at = new double[] {column, row};
    return this;
  }

  /**
   * On a Stream Deck that's too small, leaves it off.
   *
   * @return this
   */
  public Widget optional() {
    m_optional = true;
    return this;
  }

  /**
   * Sets any other raptaboard setting, by its name in a layout file, such as {@code "low_below"}.
   *
   * @param name the setting's name
   * @param value a number, text, a boolean, or a list or map of those; a color can be {@code "#FF8800"}
   * @return this
   * @throws PageException if the widget has no such setting
   */
  public Widget setting(String name, Object value) {
    Catalog.checkSetting(m_kind, name);
    return put(name, value);
  }

  /**
   * Sets the type of its topic, such as {@code "double"} or {@code "struct:Pose2d"}.
   *
   * @param type the type's name on NetworkTables
   * @return this
   * @throws PageException if the widget can't show it
   */
  public Widget dataType(String type) {
    Catalog.checkDataType(m_kind, type);
    return put("data_type", type);
  }

  /** Sets one that's known to be right. */
  Widget put(String name, Object value) {
    try {
      Json.check(value);
    } catch (IllegalArgumentException e) {
      throw new PageException(m_kind + ", setting " + name + ": " + e.getMessage() + ".");
    }
    m_settings.put(name, name.endsWith("color") ? color(value) : value);
    return this;
  }

  /** A layout file holds a color as one number: opaque, then red, green, blue. */
  static Object color(Object value) {
    return value instanceof String text && COLOR.matcher(text).matches()
        ? 0xFF000000L | Long.parseLong(text.substring(1), 16)
        : value;
  }

  double[] pageSize() {
    return m_size != null ? m_size : SIZES.getOrDefault(m_kind, new double[] {1, 1});
  }

  double[] keySize() {
    return m_size != null ? m_size : new double[] {1, 1};
  }

  @Override
  public List<Widget> keys() {
    return List.of(this);
  }
}
