package io.github.raptacon.raptaboard;

import java.util.HashMap;
import java.util.HashSet;
import java.util.Map;
import java.util.Optional;
import java.util.Set;
import java.util.function.BooleanSupplier;
import java.util.function.DoubleSupplier;
import java.util.function.Supplier;
import org.wpilib.networktables.IntegerPublisher;
import org.wpilib.networktables.NetworkTableInstance;
import org.wpilib.networktables.PubSubOption;
import org.wpilib.networktables.StringPublisher;
import org.wpilib.system.Timer;

/**
 * Everything the robot shows on the dashboard: pages, checklists, menus, values and messages. Make one in the robot's
 * constructor, and call {@link #update} once per loop.
 *
 * <pre>{@code
 * public class Robot extends TimedRobot {
 *   private final Shooter shooter = new Shooter();
 *   private final Raptaboard rb = new Raptaboard();
 *
 *   public Robot() {
 *     var speed = rb.publish("Shooter/speed", shooter::getSpeed).unit("rpm");
 *
 *     var page = new Page("flywheel", "Flywheel");
 *     page.row(gauge(speed, 0, 6000));
 *     rb.add(page);
 *   }
 *
 *   public void robotPeriodic() {
 *     rb.update();
 *   }
 * }
 * }</pre>
 *
 * <p>A page or checklist that can't be right is an exception when it's made or added, saying what to fix. When one of
 * the robot's own functions fails while it runs, such as one that reads a sensor, a robot goes on without it, with an
 * alert and a Driver Station message. Tests and the simulator stop.
 */
public final class Raptaboard {
  /** The version of what's published under /raptaboard/, for dashboards to check. */
  private static final int FORMAT = 2;

  private final NetworkTableInstance m_nt;
  private final DoubleSupplier m_clock;
  private final Failures m_failures;
  private final Map<String, Page> m_pages = new HashMap<>();
  private final Map<String, StringPublisher> m_pageTopics = new HashMap<>();
  private final Set<String> m_stopped = new HashSet<>();
  private final Values m_values;
  private final Menus m_menus;
  private final Elastic.Sender m_elastic;
  private final OpenPage m_open;
  private final ChecklistRunner m_checklists;
  private final StringPublisher m_deck;

  // Kept, as a topic goes away with its publisher.
  @SuppressWarnings("PMD.SingularField")
  private final IntegerPublisher m_format;
  private final StringPublisher m_library;

  /**
   * Uses the robot's NetworkTables. Checklists' reports have the git branch and commit: in the simulator always, and on
   * a robot if the project's {@code build.gradle} saves them, as the example robots' does.
   */
  public Raptaboard() {
    this(CodeVersion.find());
  }

  /**
   * Uses the robot's NetworkTables, and says which code the robot has.
   *
   * @param code which code it is, for the checklists' reports, such as a commit that your build saves; empty for none.
   *     It has to be the same each time the same code starts: a checklist that's going on ends when it changes.
   */
  public Raptaboard(String code) {
    this(code, NetworkTableInstance.getDefault(), Timer::getMonotonicTimestamp);
  }

  /**
   * Uses a NetworkTables and a clock of a test's own. {@link #publish} always uses the robot's, as WPILib's telemetry
   * does.
   *
   * @param code which code it is, for the checklists' reports; empty for none
   * @param nt the NetworkTables to use
   * @param clock gives the time, seconds
   */
  public Raptaboard(String code, NetworkTableInstance nt, DoubleSupplier clock) {
    this(code, nt, clock, new Failures());
  }

  Raptaboard(String code, NetworkTableInstance nt, DoubleSupplier clock, Failures failures) {
    m_nt = nt;
    m_clock = clock;
    m_failures = failures;
    m_format = nt.getIntegerTopic("/raptaboard/Format").publish();
    m_format.set(FORMAT);
    // For raptaboard's problem reports.
    m_library = nt.getStringTopic("/raptaboard/Library").publish();
    m_library.set("raptaboardlib " + LibraryVersion.VERSION + " (Java)");
    m_values = new Values(failures);
    m_menus = new Menus(nt);
    m_elastic = new Elastic.Sender(nt);
    m_open = new OpenPage(nt, m_pages, failures);
    m_checklists = new ChecklistRunner(nt, code, failures, this::add, m_open::giveWay);
    m_deck =
        nt.getStringTopic("/raptaboard/Deck/SelectedTab")
            .publish(PubSubOption.SEND_ALL, PubSubOption.KEEP_DUPLICATES);
  }

  /**
   * Checks a page and puts it on the dashboard, as one of raptaboard's Robot pages. {@link #selectTab(Page)} opens it.
   * After changing one, add it again.
   *
   * @param page the page
   * @throws PageException if it has no widgets, or another one has the same id
   */
  public void add(Page page) {
    if (page.m_placed.isEmpty()) {
      throw new PageException(page.m_title + ": add a widget before adding the page.");
    }
    if (m_pages.getOrDefault(page.m_id, page) != page) {
      throw new PageException(
          page.m_title + ": there is already another page with the id \"" + page.m_id + "\".");
    }
    var text = Json.write(page.toMap());
    m_pageTopics
        .computeIfAbsent(
            page.m_id, id -> m_nt.getStringTopic("/raptaboard/Pages/" + id).publishEx("json", "{}"))
        .set(text);
    m_pages.put(page.m_id, page);
    page.m_added = true;
  }

  /**
   * Checks a checklist and puts it on the dashboard, where people can start it, and the lists in it too. The pages that
   * go with its steps are added with it. After changing one, add it again.
   *
   * @param checklist the checklist
   * @throws ChecklistException if it has a mistake, or another one has the same id
   */
  public void add(Checklist checklist) {
    m_checklists.add(checklist);
  }

  /**
   * Takes a page off the dashboard, such as when its test ends. It goes at once, also for someone looking at it. {@link
   * #add(Page)} brings it back. Does nothing if it isn't there.
   *
   * @param page the page
   */
  public void remove(Page page) {
    if (m_pages.remove(page.m_id, page)) {
      m_pageTopics.remove(page.m_id).close();
      page.m_added = false;
    }
  }

  /**
   * The page raptaboard shows now.
   *
   * @return the page, or empty if it shows none of this robot's
   */
  public Optional<Page> openPage() {
    return Optional.ofNullable(m_open.page());
  }

  /**
   * Suggests starting a checklist, after a match for example. The dashboard shows a notice; nobody has to. Does nothing
   * while a run is going on.
   *
   * @param checklist a checklist that was added
   * @throws ChecklistException if it wasn't added
   */
  public void offer(Checklist checklist) {
    m_checklists.offer(checklist);
  }

  /**
   * The checklist run as raptaboard last sent it. An earlier answer is in its {@code results}.
   *
   * @return the run, or an empty map
   */
  public Map<String, Object> run() {
    return m_checklists.run();
  }

  /**
   * Sends a number on every {@link #update}. It goes through WPILib's telemetry, so it's in the robot's log too when
   * that is on.
   *
   * @param name its name, such as {@code "Shooter/speed"}
   * @param read reads it, such as {@code shooter::getSpeed}
   * @return which topic to show, for widgets; {@link Value#unit} sets its unit
   * @throws PageException if there's one with this name already
   */
  public Value publish(String name, DoubleSupplier read) {
    return m_values.add(name, read::getAsDouble);
  }

  /**
   * Sends true or false on every {@link #update}.
   *
   * @param name its name, such as {@code "Feeder/blocked"}
   * @param read reads it, such as {@code feeder::isBlocked}
   * @return which topic to show, for widgets
   * @throws PageException if there's one with this name already
   */
  public Value publish(String name, BooleanSupplier read) {
    return m_values.add(name, read::getAsBoolean);
  }

  /**
   * Sends anything else on every {@link #update}: text, an enum, a WPILib type such as a {@code Pose2d}, or a list or
   * array of one of those.
   *
   * @param name its name, such as {@code "Drive/pose"}
   * @param read reads it, such as {@code drivetrain::getPose}
   * @return which topic to show, for widgets
   * @throws PageException if there's one with this name already
   */
  public Value publish(String name, Supplier<?> read) {
    return m_values.add(name, read);
  }

  /**
   * Shows a menu, checkbox or label at the top of raptaboard's window, or changes the one with this title. Adding the
   * same one again does nothing, so it can be called every loop.
   *
   * <p><b>Picking or ticking one must never move the robot.</b> They're small and easy to hit by accident. For anything
   * that starts something, use a page.
   *
   * @param title its short name, such as {@code "Auto"}
   * @param item what it shows: {@link Widgets#chooser}, {@link Widgets#checkbox} or {@link Widgets#info}
   * @throws PageException if the title or hint is too long, there's no such row, or the row is full
   */
  public void menu(String title, MenuItem item) {
    m_menus.add(title, item);
  }

  /**
   * Takes a menu, checkbox or label away. Does nothing if it isn't there.
   *
   * @param title the title it was added with
   */
  public void removeMenu(String title) {
    m_menus.remove(title);
  }

  /**
   * Shows a page, such as when its test is picked. Call it once each time, not every loop. It opens at once, unless
   * someone is in the middle of something there or has turned off "Robot code can switch tabs".
   *
   * @param page a page that was added
   * @throws PageException if it wasn't added
   */
  public void selectTab(Page page) {
    if (m_pages.get(page.m_id) != page) {
      throw new PageException(page.m_title + ": add the page before selecting it.");
    }
    // By its topic, as a tab in someone's layout can have the page's title.
    selectTab("/raptaboard/Pages/" + page.m_id);
  }

  /**
   * Shows a tab. If there's none with this name, nothing changes.
   *
   * @param tab the tab's name, or its place counted from 0, such as "2"
   */
  public void selectTab(String tab) {
    m_elastic.selectTab(tab);
  }

  /**
   * Shows a tab. If there are fewer, nothing changes.
   *
   * @param tab the tab's place, counted from 0
   */
  public void selectTab(int tab) {
    selectTab(Integer.toString(tab));
  }

  /**
   * Shows a tab on the Stream Deck.
   *
   * @param tab the Deck tab's name, or its place counted from 0, such as "2"
   */
  public void selectDeckTab(String tab) {
    m_deck.set(tab);
  }

  /**
   * Shows a message over the dashboard.
   *
   * @param notification the message
   */
  public void sendNotification(Elastic.Notification notification) {
    m_elastic.sendNotification(notification);
  }

  /** Sends and reads everything once. Call it every loop, in {@code robotPeriodic}. If it stops, so do the motors. */
  public void update() {
    part("Values", m_values::update);
    // Before the pages, whose buttons give way to a checklist's step.
    part("Checklists", () -> m_checklists.update(m_clock.getAsDouble()));
    part("Page buttons", () -> m_open.update(m_clock.getAsDouble()));
  }

  private void part(String name, Runnable work) {
    if (m_stopped.contains(name)) {
      return;
    }
    try {
      work.run();
    } catch (RuntimeException e) {
      if (m_failures.strict()) {
        throw e;
      }
      // Not tried again until the code restarts, as motors would start and stop with each try.
      m_stopped.add(name);
      m_failures.tell(
          "part " + name, name + " stopped until the robot's code restarts: " + Failures.words(e));
      m_checklists.release();
      m_open.release();
    }
  }
}
