package io.github.raptacon.raptaboard;

import static org.wpilib.units.Units.Seconds;

import java.util.ArrayList;
import java.util.LinkedHashMap;
import java.util.LinkedHashSet;
import java.util.List;
import java.util.Locale;
import java.util.Map;
import java.util.Set;
import org.wpilib.units.measure.Time;

/**
 * What to check on the robot, one step at a time. Add steps in order, and then {@link Raptaboard#add(Checklist)} it. A
 * list can hold other lists, so each subsystem has its own and "After match" is made of them.
 *
 * <pre>{@code
 * var list = new Checklist("after-match", "After match").when(When.MATCH);
 * list.confirm("look", "Nothing loose or bent").text("Walk round the robot.");
 * list.enter("battery", "Battery's resting voltage").unit("V").range(0, 15);
 * list.watch("beam", "Block the beam", beamBreak(feeder::isBlocked)).ask("Does it show broken?");
 * list.run("spin", "Spin to 2000 rpm", motion(shooter.spinAt(2000)), A, 5)
 *     .check(within(shooter::getSpeed, 2000, 50));
 * rb.add(list);
 * }</pre>
 */
public final class Checklist {
  /** The reasons offered on every step. The dashboard adds "Other..." itself. */
  private static final List<String> SKIP_REASONS =
      List.of(
          "Not testable in current location",
          "Not enough time",
          "Checked by hand",
          "Part isn't installed",
          "Waiting for a repair",
          "Doesn't apply today");

  private static final int MOST_VERSION = 40;
  private static final int MOST_REASON = 80;

  final String m_id;
  final String m_title;
  final List<Step<?>> m_steps = new ArrayList<>();
  String m_text = "";
  private When m_when = When.ANY;
  private Page m_page;
  private String m_version = "";
  private List<String> m_ownReasons = List.of();

  /**
   * Starts an empty list.
   *
   * @param id a short name for topics and logs: small letters, digits and {@code -}
   * @param title its name on the dashboard
   */
  public Checklist(String id, String title) {
    if (!Page.isId(id)) {
      throw new ChecklistException(
          "Checklist id \"" + id + "\" can only have small letters, digits and \"-\" (64 at most).");
    }
    if (title.isBlank()) {
      throw new ChecklistException("Checklist \"" + id + "\" needs a title.");
    }
    m_id = id;
    m_title = title;
  }

  /**
   * Says when it's for. Left out, any time.
   *
   * @param when when it's for
   * @return this
   */
  public Checklist when(When when) {
    m_when = when;
    return this;
  }

  /**
   * Sets what's shown before it starts.
   *
   * @param text the text
   * @return this
   */
  public Checklist text(String text) {
    m_text = text;
    return this;
  }

  /**
   * Adds this list's own reasons to skip a step, offered before the usual ones.
   *
   * @param reasons the reasons, 80 characters at most
   * @return this
   */
  public Checklist skipReasons(String... reasons) {
    m_ownReasons = List.of(reasons);
    return this;
  }

  /**
   * Gives it a page, which goes with every step that has none of its own.
   *
   * @param page the page
   * @return this
   */
  public Checklist page(Page page) {
    m_page = page;
    return this;
  }

  /**
   * Names this version of the list, such as {@code "3"}. It's shown before the list starts and in its reports. Change it
   * when operators should know that the steps or limits changed.
   *
   * @param version the version, 40 characters at most
   * @return this
   */
  public Checklist version(String version) {
    if (version.length() > MOST_VERSION) {
      throw new ChecklistException(
          "Checklist \"" + m_id + "\": the version can have at most " + MOST_VERSION + " characters.");
    }
    m_version = version.strip();
    return this;
  }

  /**
   * Adds a step that was made first.
   *
   * @param step the step
   * @param <S> the kind of step
   * @return the step
   * @throws ChecklistException if the list already has a step with its id
   */
  public <S extends Step<S>> S add(S step) {
    if (m_steps.stream().anyMatch(each -> each.m_id.equals(step.m_id))) {
      throw new ChecklistException(
          step.where(this) + ": this list already has a step with that id.");
    }
    m_steps.add(step);
    return step;
  }

  /**
   * Adds a step the operator looks at and passes or fails.
   *
   * @param id its short name, used once in this list: small letters, digits and {@code -}
   * @param title what to do, in a few words
   * @return the step, to set its options
   */
  public Step.Confirm confirm(String id, String title) {
    return add(Step.confirm(id, title));
  }

  /**
   * Adds a step where the operator enters a number, unless {@link Step.Enter#choices} or {@link Step.Enter#words} says
   * otherwise.
   *
   * @param id its short name, used once in this list: small letters, digits and {@code -}
   * @param title what to enter, in a few words
   * @return the step, to set its options
   */
  public Step.Enter enter(String id, String title) {
    return add(Step.enter(id, title));
  }

  /**
   * Adds a step the robot watches for, such as a beam being blocked.
   *
   * @param id its short name, used once in this list: small letters, digits and {@code -}
   * @param title what to do, in a few words
   * @param check how the robot decides, such as one of {@link Checks}
   * @return the step, to set its options
   */
  public Step.Watch watch(String id, String title, Check check) {
    return add(Step.watch(id, title, check));
  }

  /**
   * Adds a step that runs motors while a person holds a controller button. With neither a question nor a check, adding
   * the list is an error.
   *
   * @param id its short name, used once in this list: small letters, digits and {@code -}
   * @param title what to do, in a few words
   * @param motion what to run, such as {@code motion(shooter.spinAt(2000))}, made for this step only
   * @param button the button to hold
   * @param limit the most seconds it may run at a time; 600 at most
   * @return the step, to set its options; it still needs {@link Step.Run#check} or {@link Step.Run#ask}
   */
  public Step.Run run(String id, String title, Motion motion, ControllerButton button, double limit) {
    return add(Step.run(id, title, motion, button, limit));
  }

  /**
   * Adds a step that runs motors while a person holds a controller button.
   *
   * @param id its short name, used once in this list: small letters, digits and {@code -}
   * @param title what to do, in a few words
   * @param motion what to run, such as {@code motion(shooter.spinAt(2000))}, made for this step only
   * @param button the button to hold
   * @param limit the longest it may run at a time; 600 seconds at most
   * @return the step, to set its options; it still needs {@link Step.Run#check} or {@link Step.Run#ask}
   */
  public Step.Run run(String id, String title, Motion motion, ControllerButton button, Time limit) {
    return run(id, title, motion, button, limit.in(Seconds));
  }

  /**
   * Adds another whole list as a step. The run stops here before the list's first step and shows what the list is for:
   * the operator starts it, or skips all of it.
   *
   * @param checklist the list to run
   * @return the step, to set its options
   * @throws ChecklistException if the list is already here, or would contain itself
   */
  public Step.Sublist sublist(Checklist checklist) {
    if (m_steps.stream().anyMatch(step -> step.checklist() == checklist)) {
      throw new ChecklistException(m_title + " already has the list \"" + checklist.m_title + "\".");
    }
    if (checklist.allLists().contains(this)) {
      throw new ChecklistException(
          "\"" + checklist.m_title + "\" can't go in \"" + m_title + "\": a list would contain itself.");
    }
    return add(new Step.Sublist(checklist.m_id, checklist));
  }

  /** This list and every list in it, at any depth. */
  Set<Checklist> allLists() {
    var lists = new LinkedHashSet<Checklist>();
    lists.add(this);
    for (var step : m_steps) {
      if (step.checklist() != null) {
        lists.addAll(step.checklist().allLists());
      }
    }
    return lists;
  }

  /** Every page that goes with this list, a list in it, or one of their steps. */
  Set<Page> pages() {
    var pages = new LinkedHashSet<Page>();
    for (var list : allLists()) {
      pages.add(list.m_page);
      list.m_steps.forEach(step -> pages.add(step.m_page));
    }
    pages.remove(null);
    return pages;
  }

  /** This list's own reasons to skip a step. */
  List<String> ownReasons() {
    return m_ownReasons;
  }

  /** The reasons to skip a step of this list. */
  List<String> skipReasons() {
    return reasons(m_title, m_ownReasons, SKIP_REASONS);
  }

  static List<String> reasons(String where, List<String> own, List<String> after) {
    var reasons = new LinkedHashSet<>(own);
    reasons.addAll(after);
    for (var reason : reasons) {
      if (reason.isBlank() || reason.length() > MOST_REASON) {
        throw new ChecklistException(
            where + ": a skip reason needs 1 to " + MOST_REASON + " characters, not \"" + reason + "\".");
      }
    }
    return List.copyOf(reasons);
  }

  /** Checks what can only be checked once every step is there. */
  void check() {
    var lists = new LinkedHashMap<String, Checklist>();
    for (var list : allLists()) {
      if (list.m_steps.isEmpty()) {
        throw new ChecklistException("Checklist \"" + list.m_title + "\" has no steps.");
      }
      if (lists.putIfAbsent(list.m_id, list) != null) {
        throw new ChecklistException("Two different checklists have the id \"" + list.m_id + "\".");
      }
    }
    var pages = new LinkedHashMap<String, Page>();
    for (var page : pages()) {
      if (page.m_placed.isEmpty()) {
        throw new ChecklistException(m_title + ": the page \"" + page.m_title + "\" has no widgets.");
      }
      if (pages.putIfAbsent(page.m_id, page) != null) {
        throw new ChecklistException(
            m_title + ": two different pages have the id \"" + page.m_id + "\". Make it once.");
      }
    }
  }

  /** The list as the dashboard gets it (raptaboard's schemas/robot/list.schema.json). */
  Map<String, Object> toMap() {
    var shown = new LinkedHashMap<String, Object>();
    shown.put("id", m_id);
    shown.put("title", m_title);
    shown.put("when", m_when.name().toLowerCase(Locale.ROOT));
    if (!m_text.isEmpty()) {
      shown.put("text", m_text);
    }
    if (m_page != null) {
      shown.put("page", m_page.m_id);
    }
    if (!m_version.isEmpty()) {
      shown.put("version", m_version);
    }
    shown.put("skip_reasons", skipReasons());
    shown.put("steps", m_steps.stream().map(step -> step.toMap(this)).toList());
    return shown;
  }
}
