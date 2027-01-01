package io.github.raptacon.raptaboard;

import static org.wpilib.units.Units.Seconds;

import java.io.IOException;
import java.io.UncheckedIOException;
import java.nio.file.Files;
import java.nio.file.Path;
import java.util.ArrayList;
import java.util.Arrays;
import java.util.Collection;
import java.util.LinkedHashMap;
import java.util.List;
import java.util.Map;
import java.util.regex.Pattern;
import org.wpilib.driverstation.Gamepad;
import org.wpilib.driverstation.HIDDevice;
import org.wpilib.units.measure.Time;

/**
 * One tab on the dashboard, with its Stream Deck keys, made by code. {@link Raptaboard#add(Page)} puts it on the
 * dashboard.
 *
 * <pre>{@code
 * var page = new Page("flywheel", "Flywheel");
 * page.row(graph(speed, line(SETPOINT, "Wanted")).size(6, 3), gauge(speed, 0, 6000));
 * page.row(slider(SETPOINT, 0, 6000));
 * rb.add(page);
 * }</pre>
 */
public final class Page {
  /** One grid cell in a layout file, pixels. */
  private static final double CELL = 128.0;

  /** The longest time limit a control can have, seconds. */
  private static final double MOST_LIMIT = 600.0;

  private static final Pattern ID = Pattern.compile("[a-z0-9][a-z0-9-]{0,63}");

  /** A widget and where its top left corner is, in cells or keys. */
  record Placed(Widget widget, double[] at) {}

  final String m_id;
  final String m_title;
  final List<Placed> m_placed = new ArrayList<>();
  private final Map<String, List<Placed>> m_decks = new LinkedHashMap<>();
  final List<Control> m_controls = new ArrayList<>();

  /** Has the controls' subsystems while the page is open. Null if it has none. */
  MotorOwner m_owner;

  /** Whether it's on the dashboard now. */
  boolean m_added;

  private final List<Hint> m_hints = new ArrayList<>();
  private boolean m_hasIdle;

  /** How big it's drawn, from a file: a percentage or "fit". Null for the usual. */
  private Object m_scale;

  /**
   * Starts an empty page.
   *
   * @param id a short name for files and topics: small letters, digits and {@code -}
   * @param title the tab's name
   */
  public Page(String id, String title) {
    if (!isId(id)) {
      throw new PageException(
          "Page id \"" + id + "\" can only have small letters, digits and \"-\" (64 at most).");
    }
    if (title.isBlank()) {
      throw new PageException("A page needs a title.");
    }
    m_id = id;
    m_title = title;
  }

  static boolean isId(String id) {
    return ID.matcher(id).matches();
  }

  /**
   * Starts a page from a tab arranged by hand in raptaboard. Right-click the tab there, pick <b>Copy as page</b>, and
   * paste it into a file in {@code src/main/deploy}. A whole saved layout works too.
   *
   * <p>Code can still add rows, hints and keys. The file's Stream Deck tabs aren't read.
   *
   * <pre>{@code
   * var page = Page.fromFile(Filesystem.getDeployDirectory().toPath().resolve("flywheel.json"), "flywheel");
   * }</pre>
   *
   * @param path the file
   * @param id the page's id
   * @return the page
   * @throws PageException if the file isn't a layout, or has more than one tab
   */
  public static Page fromFile(Path path, String id) {
    return fromFile(path, id, null);
  }

  /**
   * Starts a page from one tab of a layout file with several.
   *
   * @param path the file
   * @param id the page's id
   * @param tab the tab's name
   * @return the page
   * @throws PageException if the file isn't a layout, or has no such tab
   */
  public static Page fromFile(Path path, String id, String tab) {
    String text;
    try {
      text = Files.readString(path);
    } catch (IOException e) {
      throw new UncheckedIOException(e);
    }
    var layout = Json.readObject(text);
    if (layout == null) {
      throw new PageException(path + " isn't a raptaboard layout file: it isn't JSON.");
    }
    try {
      var tabs = new LinkedHashMap<String, Map<?, ?>>();
      for (var each : (List<?>) layout.get("tabs")) {
        var found = (Map<?, ?>) each;
        if (!found.containsKey("deck")) {
          tabs.put((String) found.get("name"), found);
        }
      }
      var name = tab == null && tabs.size() == 1 ? tabs.keySet().iterator().next() : tab;
      if (!tabs.containsKey(name)) {
        throw new PageException(
            path + ": choose a tab, one of: " + String.join(", ", tabs.keySet()) + ".");
      }
      var page = new Page(id, name);
      double cell = layout.containsKey("grid_size") ? number(layout.get("grid_size")) : CELL;
      page.m_scale = tabs.get(name).get("scale");
      var grid = (Map<?, ?>) tabs.get(name).get("grid_layout");
      if (grid.get("layouts") instanceof List<?> holders) {
        for (var each : holders) {
          var children = ((Map<?, ?>) each).get("children");
          page.addFromFile((Map<?, ?>) each, cell, children == null ? List.of() : (List<?>) children);
        }
      }
      for (var each : (List<?>) grid.get("containers")) {
        page.addFromFile((Map<?, ?>) each, cell, null);
      }
      return page;
    } catch (ClassCastException | NullPointerException e) {
      throw new PageException(path + " isn't a raptaboard layout file: " + e.getMessage());
    }
  }

  private static double number(Object value) {
    return ((Number) value).doubleValue();
  }

  @SuppressWarnings("unchecked")
  private void addFromFile(Map<?, ?> from, double cell, List<?> children) {
    var settings = (Map<String, Object>) from.get("properties");
    var widget =
        new Widget(
            (String) from.get("type"),
            (String) from.get("title"),
            settings == null ? Map.of() : settings,
            children);
    widget.size(number(from.get("width")) / cell, number(from.get("height")) / cell);
    // Not place(): raptaboard lets people put one partly over another on purpose.
    m_placed.add(
        new Placed(widget, new double[] {number(from.get("x")) / cell, number(from.get("y")) / cell}));
  }

  private static boolean overlaps(double[] at, double[] size, double[] other, double[] otherSize) {
    // A tiny gap is allowed for, as opened files can have fractions of a cell.
    return at[0] + size[0] > other[0] + 1e-6
        && other[0] + otherSize[0] > at[0] + 1e-6
        && at[1] + size[1] > other[1] + 1e-6
        && other[1] + otherSize[1] > at[1] + 1e-6;
  }

  private void place(Widget widget, double[] at) {
    for (var other : m_placed) {
      if (overlaps(at, widget.pageSize(), other.at(), other.widget().pageSize())) {
        throw new PageException(
            String.format(
                "%s: \"%s\" at %s is on top of \"%s\" at %s. Move one, or make it smaller.",
                m_title, widget.m_title, Arrays.toString(at), other.widget().m_title, Arrays.toString(other.at())));
      }
    }
    m_placed.add(new Placed(widget.copy(), at));
  }

  /**
   * Adds widgets left to right, below everything already on the page. One with {@link Widget#at} goes to that place
   * instead.
   *
   * @param widgets the widgets, from the left
   * @throws PageException if two widgets would overlap
   */
  public void row(Widget... widgets) {
    double top = m_placed.stream().mapToDouble(p -> p.at()[1] + p.widget().pageSize()[1]).max().orElse(0);
    double column = 0;
    for (var widget : widgets) {
      if (widget.m_at != null) {
        place(widget, widget.m_at);
      } else {
        place(widget, new double[] {column, top});
        column += widget.pageSize()[0];
      }
    }
  }

  /**
   * Sets the page's Stream Deck keys, the most important first. They're arranged for each model. On a deck that's too
   * small, keys made with {@link Widget#optional} are left off, the last ones first.
   *
   * @param keys the keys
   * @throws PageException if the keys that aren't optional don't fit on a model
   */
  public void deck(Keys... keys) {
    arrange(Catalog.DECKS.keySet(), keys);
  }

  /**
   * Sets one Stream Deck model's keys, in place of what {@link #deck} arranged for it. {@link Widget#at} on a key
   * chooses its place.
   *
   * @param model the model: {@code "mk2"}, {@code "mini"}, {@code "xl"} or {@code "neo"}
   * @param keys the keys
   * @throws PageException if there's no such model, or the keys don't fit
   */
  public void deckFor(String model, Keys... keys) {
    if (!Catalog.DECKS.containsKey(model)) {
      throw new PageException(
          "There is no Stream Deck model \"" + model + "\", only: " + String.join(", ", Catalog.DECKS.keySet()) + ".");
    }
    arrange(List.of(model), keys);
  }

  private void arrange(Collection<String> models, Keys... keys) {
    var every = Arrays.stream(keys).flatMap(each -> each.keys().stream()).map(Widget::copy).toList();
    if (every.isEmpty()) {
      throw new PageException(m_title + ": deck needs at least one key.");
    }
    var arranged = new LinkedHashMap<String, List<Placed>>();
    for (var model : models) {
      var deck = Catalog.DECKS.get(model);
      var left = new ArrayList<>(every);
      var placed = fit(left, deck);
      while (placed == null) {
        int last = left.size() - 1;
        while (last >= 0 && !left.get(last).m_optional) {
          last--;
        }
        if (last < 0) {
          throw new PageException(
              String.format(
                  "%s: the keys don't fit on the %s Stream Deck (%d by %d keys). Make some optional(), or use"
                      + " deckFor for the models you have.",
                  m_title, model, deck.columns(), deck.rows()));
        }
        left.remove(last);
        placed = fit(left, deck);
      }
      arranged.put(model, placed);
    }
    m_decks.putAll(arranged);
  }

  /** Puts each key in the first free place, along each row from the top left. Null if they don't fit. */
  private static List<Placed> fit(List<Widget> keys, Catalog.Deck deck) {
    var placed = new ArrayList<Placed>();
    // Keys placed by hand first, so the others go round them.
    for (boolean byHand : new boolean[] {true, false}) {
      for (var key : keys) {
        if ((key.m_at != null) != byHand) {
          continue;
        }
        var places = new ArrayList<double[]>();
        if (byHand) {
          places.add(key.m_at);
        } else {
          for (int row = 0; row < deck.rows(); row++) {
            for (int column = 0; column < deck.columns(); column++) {
              places.add(new double[] {column, row});
            }
          }
        }
        var size = key.keySize();
        var free =
            places.stream()
                .filter(at -> at[0] + size[0] <= deck.columns() && at[1] + size[1] <= deck.rows())
                .filter(
                    at ->
                        placed.stream()
                            .noneMatch(p -> overlaps(at, size, p.at(), p.widget().keySize())))
                .findFirst();
        if (free.isEmpty()) {
          return null;
        }
        placed.add(new Placed(key, free.get()));
      }
    }
    return placed;
  }

  /**
   * Shows what one of the robot's own buttons does, above the page.
   *
   * <p>It's only text and a picture, which lights up while the button is down. The button is one your robot code has
   * bound already, in its usual way, and works as it does without the page. Nothing checks that the hint is right, so
   * change both together.
   *
   * @param title what it does, in a few words, such as {@code "Run the intake"}
   * @param button the button: {@code FACE_DOWN} is A on an Xbox controller
   * @param port the controller's number in the Driver Station
   * @return the hint, to say more about
   */
  public Hint hint(String title, Gamepad.Button button, int port) {
    Controls.checkPort(port);
    return add(new Hint(title, Controls.placeOf(button), port, Controls.inUse(port, button)));
  }

  /**
   * Shows what one of the robot's own buttons does, above the page.
   *
   * @param title what it does, in a few words
   * @param button the button: {@code FACE_DOWN} is A on an Xbox controller
   * @param controller the WPILib controller your code has for it
   * @return the hint, to say more about
   * @see #hint(String, Gamepad.Button, int)
   */
  public Hint hint(String title, Gamepad.Button button, HIDDevice controller) {
    return hint(title, button, controller.getHID().getPort());
  }

  /**
   * Shows what one of the robot's sticks or triggers does, above the page.
   *
   * @param title what it does, in a few words
   * @param axis the trigger, or one of the stick's axes
   * @param port the controller's number in the Driver Station
   * @return the hint, to say more about
   * @see #hint(String, Gamepad.Button, int)
   */
  public Hint hint(String title, Gamepad.Axis axis, int port) {
    Controls.checkPort(port);
    return add(new Hint(title, Controls.placeOf(axis), port, Controls.inUse(port, axis)));
  }

  /**
   * Shows what one of the robot's sticks or triggers does, above the page.
   *
   * @param title what it does, in a few words
   * @param axis the trigger, or one of the stick's axes
   * @param controller the WPILib controller your code has for it
   * @return the hint, to say more about
   * @see #hint(String, Gamepad.Button, int)
   */
  public Hint hint(String title, Gamepad.Axis axis, HIDDevice controller) {
    return hint(title, axis, controller.getHID().getPort());
  }

  private Hint add(Hint hint) {
    m_hints.add(hint);
    return hint;
  }

  /**
   * Lets a controller button run motors while this page is open in raptaboard.
   *
   * <p>This is the ready-made way to run motors from a page, for a test with no buttons of its own. To only say what
   * buttons you've bound yourself do, use {@link #hint(String, Gamepad.Button, int)}; a page can have both.
   *
   * <p>They run only while the robot is enabled in Utility mode with no FMS. They stop when the button is let go, the
   * time is up, or raptaboard shows something else. <b>Ending the command must stop the motors.</b>
   *
   * <p>While the page is open then, it owns the subsystems of all its controls: their default commands and normal
   * buttons do nothing. One control runs at a time. A checklist's {@code run} step comes first, and the page's controls
   * wait until it's done.
   *
   * @param title what it does, in a few words, such as {@code "Spin at the setpoint"}
   * @param motion what to run, such as {@code motion(shooter.followSetpoint())}, made for this page only
   * @param button the button to hold
   * @param limit the most seconds it may run at a time; 600 at most
   * @return the control, to make it a {@link Control#toggle}
   * @throws PageException if something here can't work, or the page is added already
   */
  public Control control(String title, Motion motion, ControllerButton button, double limit) {
    checkNotAdded();
    if (title.isBlank()) {
      throw new PageException(m_title + ": a control needs a title.");
    }
    var where = m_title + ", control \"" + title + "\"";
    if (!(limit > 0 && limit <= MOST_LIMIT)) {
      throw new PageException(
          where + ": the limit is more than 0 and at most " + Texts.number(MOST_LIMIT) + " s, not " + limit + ".");
    }
    for (var other : m_controls) {
      if (other.m_button.isSameAs(button)) {
        throw new PageException(where + ": " + button + " is already for \"" + other.m_title + "\".");
      }
    }
    own(where, motion);
    var control = new Control(this, title.strip(), motion, button, limit);
    m_controls.add(control);
    return control;
  }

  /**
   * Lets a controller button run motors while this page is open in raptaboard.
   *
   * @param title what it does, in a few words
   * @param motion what to run, made for this page only
   * @param button the button to hold
   * @param limit the longest it may run at a time; 600 seconds at most
   * @return the control, to make it a {@link Control#toggle}
   * @throws PageException if something here can't work, or the page is added already
   * @see #control(String, Motion, ControllerButton, double)
   */
  public Control control(String title, Motion motion, ControllerButton button, Time limit) {
    return control(title, motion, button, limit.in(Seconds));
  }

  /**
   * Runs something while the page has its controls' subsystems and no button is held. An arm needs one that holds it up,
   * as its default command is off then.
   *
   * @param motion what to run, made for this page only
   * @return this
   * @throws PageException if the page has one, is added already, or the command is used elsewhere
   */
  public Page idle(Motion motion) {
    checkNotAdded();
    var where = m_title + ", idle";
    if (m_hasIdle) {
      throw new PageException(where + ": it has one already.");
    }
    own(where, motion);
    m_owner.setIdle(motion);
    m_hasIdle = true;
    return this;
  }

  void checkNotAdded() {
    if (m_added) {
      throw new PageException(m_title + ": add its controls before adding it to the dashboard.");
    }
  }

  private void own(String where, Motion motion) {
    if (m_owner == null) {
      m_owner = motion.newOwner("Page: " + m_title);
    }
    try {
      m_owner.add(motion);
    } catch (IllegalArgumentException e) {
      throw new PageException(
          where + ": its command can't be used here. Make a new one for the page. " + e.getMessage());
    }
  }

  /** The hints in use now, as places in the page's controls. */
  List<Integer> hintsInUse() {
    var used = new ArrayList<Integer>();
    for (int i = 0; i < m_hints.size(); i++) {
      if (m_hints.get(i).m_inUse.getAsBoolean()) {
        used.add(m_controls.size() + i);
      }
    }
    return used;
  }

  private static Map<String, Object> container(Placed placed, double[] size) {
    var widget = placed.widget();
    var container = new LinkedHashMap<String, Object>();
    container.put("title", widget.m_title);
    container.put("x", placed.at()[0] * CELL);
    container.put("y", placed.at()[1] * CELL);
    container.put("width", size[0] * CELL);
    container.put("height", size[1] * CELL);
    container.put("type", widget.m_kind);
    container.put("properties", widget.m_settings);
    if (widget.m_children != null) {
      container.put("children", widget.m_children);
    }
    return container;
  }

  private static Map<String, Object> tab(String name, List<Placed> placed, boolean deck) {
    var layouts = new ArrayList<Object>();
    var containers = new ArrayList<Object>();
    for (var each : placed) {
      var size = deck ? each.widget().keySize() : each.widget().pageSize();
      (each.widget().m_children != null ? layouts : containers).add(container(each, size));
    }
    var grid = new LinkedHashMap<String, Object>();
    grid.put("layouts", layouts);
    grid.put("containers", containers);
    var tab = new LinkedHashMap<String, Object>();
    tab.put("name", name);
    tab.put("grid_layout", grid);
    return tab;
  }

  /** The widgets as a layout file has them, for a checklist's step. */
  List<?> containers() {
    return (List<?>) ((Map<?, ?>) tab(m_title, m_placed, false).get("grid_layout")).get("containers");
  }

  private List<Map<String, Object>> decks() {
    var decks = new ArrayList<Map<String, Object>>();
    m_decks.forEach(
        (model, keys) -> {
          var tab = tab("Deck: " + m_title + " (" + model + ")", keys, true);
          tab.put("deck", Map.of("model", model));
          decks.add(tab);
        });
    return decks;
  }

  private Map<String, Object> tab() {
    var tab = tab(m_title, m_placed, false);
    if (m_scale != null) {
      tab.put("scale", m_scale);
    }
    return tab;
  }

  /** The page as the dashboard gets it (raptaboard's schemas/robot/page.schema.json). */
  Map<String, Object> toMap() {
    var page = new LinkedHashMap<String, Object>();
    page.put("id", m_id);
    page.put("title", m_title);
    page.put("tab", tab());
    if (!m_decks.isEmpty()) {
      page.put("decks", decks());
    }
    // The hints last: the state counts the others from 0.
    var controls = new ArrayList<Object>(m_controls.stream().map(Control::toMap).toList());
    controls.addAll(m_hints.stream().map(Hint::toMap).toList());
    if (!controls.isEmpty()) {
      page.put("controls", controls);
    }
    return page;
  }

  /**
   * Writes the page as a layout file that raptaboard can open. An existing file is replaced.
   *
   * @param path the file, such as {@code flywheel.json}
   */
  public void save(Path path) {
    var tabs = new ArrayList<Object>(List.of(tab()));
    tabs.addAll(decks());
    var layout = new LinkedHashMap<String, Object>();
    layout.put("version", 1.0);
    layout.put("grid_size", (int) CELL);
    layout.put("tabs", tabs);
    try {
      Files.writeString(path, Json.write(layout) + "\n");
    } catch (IOException e) {
      throw new UncheckedIOException(e);
    }
  }
}
