package io.github.raptacon.raptaboard;

import static org.wpilib.units.Units.Seconds;

import java.util.ArrayList;
import java.util.Collections;
import java.util.LinkedHashMap;
import java.util.List;
import java.util.Locale;
import java.util.Map;
import java.util.Objects;
import org.wpilib.units.measure.Time;

/**
 * One step of a {@link Checklist}. Usually the list makes it, and the methods here set its options:
 *
 * <pre>{@code
 * list.watch("beam", "Block the feeder's beam", beamBreak(feeder::isBlocked)).ask("Does it show broken?");
 * }</pre>
 *
 * <p>It can also be made first, with {@link #confirm}, {@link #enter} or {@link #watch}, and then added with {@link
 * Checklist#add}, which suits loops and helper methods.
 *
 * @param <S> the kind of step
 */
public abstract sealed class Step<S extends Step<S>> {
  /** The most grid cells a step's widgets can take, across or down. */
  private static final int MOST_CELLS = 24;

  /** The seconds a step's graph shows unless it has its own time: this, or 15 s past the step's limit. */
  private static final double GRAPH_SHOWS = 30.0;

  /** The seconds a step's graph keeps to look back through while paused. */
  private static final double GRAPH_KEEPS = 300.0;

  /** The longest time limit a step can have, seconds. */
  private static final double MOST_LIMIT = 600.0;

  final String m_id;
  final String m_title;
  String m_text = "";
  Page m_page;
  private List<String> m_live = List.of();
  private List<Widget> m_widgets;
  private List<String> m_skipReasons = List.of();

  private Step(String id, String title) {
    if (!Page.isId(id)) {
      throw new ChecklistException(
          "Step id \"" + id + "\" can only have small letters, digits and \"-\" (64 at most).");
    }
    if (title.isBlank()) {
      throw new ChecklistException("Step \"" + id + "\" needs a title.");
    }
    m_id = id;
    m_title = title;
  }

  /**
   * A step the operator looks at and passes or fails.
   *
   * @param id its short name, used once in its list: small letters, digits and {@code -}
   * @param title what to do, in a few words
   * @return the step
   */
  public static Confirm confirm(String id, String title) {
    return new Confirm(id, title);
  }

  /**
   * A step where the operator enters a number, unless {@link Enter#choices} or {@link Enter#words} says otherwise.
   *
   * @param id its short name, used once in its list: small letters, digits and {@code -}
   * @param title what to enter, in a few words
   * @return the step
   */
  public static Enter enter(String id, String title) {
    return new Enter(id, title);
  }

  /**
   * A step the robot watches for, such as a beam being blocked.
   *
   * @param id its short name, used once in its list: small letters, digits and {@code -}
   * @param title what to do, in a few words
   * @param check how the robot decides, such as one of {@link Checks}
   * @return the step
   */
  public static Watch watch(String id, String title, Check check) {
    return new Watch(id, title, check);
  }

  /**
   * A step that runs motors while a person holds a controller button.
   *
   * @param id its short name, used once in its list: small letters, digits and {@code -}
   * @param title what to do, in a few words
   * @param motion what to run, such as {@code motion(shooter.spinAt(2000))}, made for this step only
   * @param button the button to hold
   * @param limit the most seconds it may run at a time; 600 at most
   * @return the step, which still needs {@link Run#check} or {@link Run#ask}
   */
  public static Run run(String id, String title, Motion motion, ControllerButton button, double limit) {
    return new Run(id, title, motion, button, limit);
  }

  /**
   * A step that runs motors while a person holds a controller button.
   *
   * @param id its short name, used once in its list: small letters, digits and {@code -}
   * @param title what to do, in a few words
   * @param motion what to run, such as {@code motion(shooter.spinAt(2000))}, made for this step only
   * @param button the button to hold
   * @param limit the longest it may run at a time; 600 seconds at most
   * @return the step, which still needs {@link Run#check} or {@link Run#ask}
   */
  public static Run run(String id, String title, Motion motion, ControllerButton button, Time limit) {
    return run(id, title, motion, button, limit.in(Seconds));
  }

  @SuppressWarnings("unchecked")
  final S self() {
    return (S) this;
  }

  /**
   * Sets the full instructions.
   *
   * @param text the text
   * @return this
   */
  public S text(String text) {
    m_text = text;
    return self();
  }

  /**
   * Shows topics' values beside it.
   *
   * @param topics the topics, such as {@code "/Telemetry/Feeder/beamBroken"}
   * @return this
   */
  public S live(String... topics) {
    m_live = List.of(topics);
    return self();
  }

  /**
   * Shows widgets with it, side by side unless they have a place of their own. They're for looking at: they take no
   * taps. Left out, it shows what its check reads. With none given, it shows nothing.
   *
   * @param widgets the widgets
   * @return this
   */
  public S widgets(Widget... widgets) {
    m_widgets = List.of(widgets);
    return self();
  }

  /**
   * Adds this step's own reasons to skip it, offered before the usual ones.
   *
   * @param reasons the reasons, 80 characters at most
   * @return this
   */
  public S skipReasons(String... reasons) {
    m_skipReasons = List.of(reasons);
    return self();
  }

  /**
   * Gives it a page, for controls or more room. The step gets a button that opens it. Adding the list adds the page.
   *
   * @param page the page
   * @return this
   */
  public S page(Page page) {
    m_page = page;
    return self();
  }

  abstract String kind();

  /** The list it runs, or null. */
  Checklist checklist() {
    return null;
  }

  /** What it's known by in messages. */
  final String where(Checklist list) {
    return list.m_title + ", step \"" + m_id + "\"";
  }

  /** Adds what only this kind of step has. */
  void addSettings(Map<String, Object> shown, String where) {}

  /** The step's time limit, seconds, or 0. */
  double limitSeconds() {
    return 0;
  }

  /** The reasons this step has of its own. */
  List<String> ownReasons() {
    return m_skipReasons;
  }

  /** The widgets to show if there were none given. */
  List<Widget> usualWidgets(Checklist list) {
    return List.of();
  }

  /** Everything the dashboard is told about it. */
  final Map<String, Object> toMap(Checklist list) {
    var where = where(list);
    var shown = new LinkedHashMap<String, Object>();
    shown.put("id", m_id);
    shown.put("kind", kind());
    shown.put("title", m_title);
    if (!m_text.isEmpty()) {
      shown.put("text", m_text);
    }
    if (!m_live.isEmpty()) {
      for (var topic : m_live) {
        if (!topic.startsWith("/")) {
          throw new ChecklistException(where + ": live topic \"" + topic + "\" has to start with \"/\".");
        }
      }
      shown.put("live", m_live);
    }
    addSettings(shown, where);
    var widgets = placed(where, m_widgets != null ? m_widgets : usualWidgets(list));
    if (!widgets.isEmpty()) {
      shown.put("widgets", widgets);
    }
    if (m_page != null) {
      shown.put("page", m_page.m_id);
    }
    if (!ownReasons().isEmpty()) {
      shown.put("skip_reasons", Checklist.reasons(where, ownReasons(), list.skipReasons()));
    }
    return shown;
  }

  /** The step's widgets as a layout file has them, placed as on a page. */
  private List<?> placed(String where, List<Widget> widgets) {
    var page = new Page("step", "Widgets");
    try {
      page.row(widgets.stream().map(this::withTime).toArray(Widget[]::new));
    } catch (PageException e) {
      throw new ChecklistException(where + ": " + e.getMessage());
    }
    for (var placed : page.m_placed) {
      var size = placed.widget().pageSize();
      if (placed.at()[0] + size[0] > MOST_CELLS || placed.at()[1] + size[1] > MOST_CELLS) {
        throw new ChecklistException(
            String.format(
                "%s: \"%s\" is outside the %d by %d cells.",
                where, placed.widget().m_title, MOST_CELLS, MOST_CELLS));
      }
    }
    return page.containers();
  }

  /** A graph with enough time on it to review the step; any other widget as it is. */
  private Widget withTime(Widget widget) {
    if (!widget.m_kind.equals("Graph")) {
      return widget;
    }
    var graph = widget.copy();
    double limit = limitSeconds();
    // The step at its longest, and time to answer after it. Never less than the step's limit.
    double shows =
        graph.m_settings.get("time_displayed") instanceof Number own
            ? own.doubleValue()
            : Math.max(GRAPH_SHOWS, limit + 15.0);
    graph.m_settings.put("time_displayed", Math.max(shows, limit));
    graph.m_settings.putIfAbsent("history_kept", GRAPH_KEEPS);
    return graph;
  }

  /** A step the operator looks at and passes or fails. */
  public static final class Confirm extends Step<Confirm> {
    private Confirm(String id, String title) {
      super(id, title);
    }

    @Override
    String kind() {
      return "confirm";
    }
  }

  /** A step where the operator enters a number, text, or one of several choices. */
  public static final class Enter extends Step<Enter> {
    private String m_unit = "";
    private Double m_low;
    private Double m_high;
    private List<String> m_choices = List.of();
    private boolean m_words;

    private Enter(String id, String title) {
      super(id, title);
    }

    /**
     * Sets the number's unit.
     *
     * @param unit the unit, such as {@code "V"}
     * @return this
     */
    public Enter unit(String unit) {
      m_unit = unit;
      return this;
    }

    /**
     * Sets which numbers make sense. Others aren't taken.
     *
     * @param low the smallest
     * @param high the largest
     * @return this
     */
    public Enter range(double low, double high) {
      return atLeast(low).atMost(high);
    }

    /**
     * Sets the smallest number that makes sense. Smaller ones aren't taken.
     *
     * @param low the smallest
     * @return this
     */
    public Enter atLeast(double low) {
      m_low = low;
      return this;
    }

    /**
     * Sets the largest number that makes sense. Larger ones aren't taken.
     *
     * @param high the largest
     * @return this
     */
    public Enter atMost(double high) {
      m_high = high;
      return this;
    }

    /**
     * Takes one of several things, instead of a number.
     *
     * @param choices what to pick from
     * @return this
     */
    public Enter choices(String... choices) {
      m_choices = List.of(choices);
      return this;
    }

    /**
     * Takes any text, instead of a number.
     *
     * @return this
     */
    public Enter words() {
      m_words = true;
      return this;
    }

    @Override
    String kind() {
      return "enter";
    }

    @Override
    void addSettings(Map<String, Object> shown, String where) {
      boolean numeric = !m_unit.isEmpty() || m_low != null || m_high != null;
      if ((m_words || !m_choices.isEmpty()) && numeric) {
        throw new ChecklistException(where + ": a unit and range are only for a number.");
      }
      if (m_words && !m_choices.isEmpty()) {
        throw new ChecklistException(where + ": use choices or words, not both.");
      }
      if (m_choices.stream().distinct().count() != m_choices.size()) {
        throw new ChecklistException(where + ": the same choice is there twice.");
      }
      if (m_low != null && m_high != null && m_low > m_high) {
        throw new ChecklistException(
            where + ": low (" + Texts.number(m_low) + ") is above high (" + Texts.number(m_high) + ").");
      }
      if (!m_unit.isEmpty()) {
        shown.put("unit", m_unit);
      }
      if (m_low != null) {
        shown.put("min", m_low);
      }
      if (m_high != null) {
        shown.put("max", m_high);
      }
      shown.put("value", !m_choices.isEmpty() ? "choice" : m_words ? "text" : "number");
      if (!m_choices.isEmpty()) {
        shown.put("choices", m_choices);
      }
    }
  }

  /** A step that the robot decides, or the robot and the operator together. */
  abstract static sealed class Decided<S extends Decided<S>> extends Step<S> {
    Check m_check;
    String m_ask = "";
    Verdict m_verdict;
    private Boolean m_acknowledge;
    Double m_limit;

    private Decided(String id, String title) {
      super(id, title);
    }

    /**
     * Asks the operator a question too: the step passes only if the robot's check passes and they say yes.
     *
     * @param question the question
     * @return this
     */
    public S ask(String question) {
      m_ask = question;
      return self();
    }

    /**
     * Chooses who decides. Left out, {@code BOTH} with a question and {@code ROBOT} without.
     *
     * @param verdict who decides
     * @return this
     */
    public S verdict(Verdict verdict) {
      m_verdict = verdict;
      return self();
    }

    /**
     * Chooses whether a step that passed waits for the operator to tap Next, so they see that it passed. Left out, every
     * check waits but {@link Checks#seen}. When saying yes to the question is the last thing the step needed, that tap
     * is enough.
     *
     * @param acknowledge whether to wait
     * @return this
     */
    public S acknowledge(boolean acknowledge) {
      m_acknowledge = acknowledge;
      return self();
    }

    @Override
    double limitSeconds() {
      return m_limit == null ? 0 : m_limit;
    }

    Verdict verdict() {
      return m_verdict != null
          ? m_verdict
          : m_ask.isBlank()
              ? Verdict.ROBOT
              : m_check == null ? Verdict.OPERATOR : Verdict.BOTH;
    }

    /** What its check reads, or null. */
    final Reading reading() {
      return m_check == null ? null : m_check.reading();
    }

    @Override
    List<Widget> usualWidgets(Checklist list) {
      var reading = reading();
      return reading == null
          ? List.of()
          : List.of(reading.widget(ChecklistRunner.READINGS + "/" + list.m_id + "/" + m_id));
    }

    @Override
    void addSettings(Map<String, Object> shown, String where) {
      var verdict = verdict();
      if ((verdict == Verdict.ROBOT) != m_ask.isBlank()) {
        throw new ChecklistException(
            where + ": verdict " + verdict + (m_ask.isBlank() ? " needs a question." : " has no question."));
      }
      if (verdict == Verdict.ROBOT && m_check.needsAsk()) {
        throw new ChecklistException(
            where + " needs an ask: this check goes on until the operator answers.");
      }
      if (m_limit != null && !(m_limit > 0 && m_limit <= MOST_LIMIT)) {
        throw new ChecklistException(
            where + ": the limit is more than 0 and at most " + Texts.number(MOST_LIMIT) + " s, not " + m_limit + ".");
      }
      if (verdict != Verdict.ROBOT) {
        shown.put("verdict", verdict.name().toLowerCase(Locale.ROOT));
        shown.put("ask", m_ask);
      }
      // Going on at once would take away the light or the number before they've seen it.
      if (m_acknowledge != null ? m_acknowledge : reading() != null) {
        shown.put("acknowledge", true);
      }
      if (m_limit != null) {
        shown.put("limit_s", m_limit);
      }
    }
  }

  /** A step the robot watches for, such as a beam being blocked. */
  public static final class Watch extends Decided<Watch> {
    private Watch(String id, String title, Check check) {
      super(id, title);
      if (check == null) {
        throw new ChecklistException("Step \"" + id + "\" needs a check, such as moved(...).");
      }
      m_check = check;
    }

    /**
     * Fails it after this long, not counting the wait for an answer. Left out, it waits.
     *
     * @param seconds the time, seconds; 600 at most
     * @return this
     */
    public Watch limit(double seconds) {
      m_limit = seconds;
      return this;
    }

    /**
     * Fails it after this long, not counting the wait for an answer. Left out, it waits.
     *
     * @param time the time; 600 seconds at most
     * @return this
     */
    public Watch limit(Time time) {
      return limit(time.in(Seconds));
    }

    @Override
    String kind() {
      return "watch";
    }
  }

  /**
   * A step that runs motors while a person holds a controller button.
   *
   * <p>The motors run only while the robot is enabled in Utility mode with no FMS, and stop when the button is let go,
   * the check has decided, or the time is up. With a question they run on after the check has passed, for as long as the
   * button is held, so there's time to look. Letting go brings the answers.
   */
  public static final class Run extends Decided<Run> {
    final Motion m_motion;
    final ControllerButton m_button;
    private Motion m_idle;
    private boolean m_toggle;

    /** Has its subsystems while it's up. Null until its list is added. */
    private MotorOwner m_owner;

    private Run(String id, String title, Motion motion, ControllerButton button, double limit) {
      super(id, title);
      m_motion = Objects.requireNonNull(motion, "motion");
      m_button = Objects.requireNonNull(button, "button");
      m_limit = limit;
    }

    /**
     * Sets how the robot decides, looking only while the motors run. Left out, the operator decides once they've let
     * go, so it needs {@link #ask}.
     *
     * @param check how, such as {@link Checks#within}
     * @return this
     */
    public Run check(Check check) {
      m_check = check;
      return this;
    }

    /**
     * One press turns the motors on and the next off, for when a person can't hold the button and do the step too.
     * Disabling the robot turns them off as well.
     *
     * @return this
     */
    public Run toggle() {
      m_toggle = true;
      return this;
    }

    /**
     * Runs something while the button isn't held. An arm needs one that holds it up, as its default command is off.
     *
     * @param motion what to run, made for this step only
     * @return this
     * @throws ChecklistException if its list is added already
     */
    public Run idle(Motion motion) {
      if (m_owner != null) {
        throw new ChecklistException("Step \"" + m_id + "\": set its idle before adding its checklist.");
      }
      m_idle = motion;
      return this;
    }

    boolean isToggle() {
      return m_toggle;
    }

    MotorOwner owner() {
      return m_owner;
    }

    /** Gets its motions ready to run. Does nothing the second time. */
    void own(Checklist list) {
      if (m_owner != null) {
        return;
      }
      var owner = m_motion.newOwner("Checklist: " + m_title);
      try {
        owner.add(m_motion);
        if (m_idle != null) {
          owner.add(m_idle);
          owner.setIdle(m_idle);
        }
      } catch (IllegalArgumentException e) {
        throw new ChecklistException(
            where(list)
                + ": its command (or idle) can't be used here. Make a new one for the step. "
                + e.getMessage());
      }
      m_owner = owner;
    }

    @Override
    String kind() {
      return "run";
    }

    @Override
    void addSettings(Map<String, Object> shown, String where) {
      if (m_check == null && (m_ask.isBlank() || verdict() != Verdict.OPERATOR)) {
        throw new ChecklistException(where + " needs a check, or an ask for the operator to decide.");
      }
      super.addSettings(shown, where);
      shown.put("control", m_toggle ? "toggle" : "hold");
      shown.put("controller", m_button.toMap());
    }
  }

  /** Another whole list as a step. Made with {@link Checklist#sublist(Checklist)}. */
  public static final class Sublist extends Step<Sublist> {
    private final Checklist m_checklist;

    Sublist(String id, Checklist checklist) {
      super(id, checklist.m_title);
      m_checklist = checklist;
    }

    @Override
    String kind() {
      return "list";
    }

    @Override
    Checklist checklist() {
      return m_checklist;
    }

    @Override
    List<String> ownReasons() {
      var reasons = new ArrayList<>(super.ownReasons());
      reasons.addAll(m_checklist.ownReasons());
      return Collections.unmodifiableList(reasons);
    }

    @Override
    void addSettings(Map<String, Object> shown, String where) {
      if (m_text.isEmpty() && !m_checklist.m_text.isEmpty()) {
        shown.put("text", m_checklist.m_text);
      }
      shown.put("list", m_checklist.m_id);
    }
  }
}
