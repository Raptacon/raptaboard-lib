package io.github.raptacon.raptaboard;

import java.util.HashSet;
import java.util.LinkedHashMap;
import java.util.List;
import java.util.Map;
import java.util.Set;
import java.util.stream.Collectors;
import java.util.stream.Stream;

/** Runs what the open page's buttons ask for, and keeps everything else off their subsystems. */
final class PageMotors {
  /** How many loops after a checklist's step last needed its motors a page may have them again. */
  private static final int LOOPS_TO_WAIT = 3;

  private final Failures m_failures;

  /** The page that's open, if it has controls. Null if not. */
  private Page m_up;

  /** The buttons that have to be let go before they count. */
  private Set<Control> m_down = new HashSet<>();

  private Control m_running;
  private double m_ranFrom;
  private String m_whyStopped = "";
  private int m_wait;

  PageMotors(Failures failures) {
    m_failures = failures;
  }

  /** A checklist's step needs its motors now: stops, and waits until it's done. */
  void giveWay() {
    m_wait = LOOPS_TO_WAIT;
    release();
  }

  /**
   * Decides what runs, every loop.
   *
   * @param open the page that's open, or null
   * @param now the time, seconds
   * @return what the dashboard is told
   */
  Map<String, Object> look(Page open, double now) {
    m_wait = Math.max(0, m_wait - 1);
    var page = open == null || open.m_controls.isEmpty() ? null : open;
    if (page != m_up) {
      release();
      m_up = page;
      m_down = page == null ? new HashSet<>() : new HashSet<>(page.m_controls);
      m_whyStopped = "";
    }
    if (page == null) {
      return new LinkedHashMap<>();
    }
    var owner = page.m_owner;
    m_failures.check(owner);
    if (m_wait > 0) {
      return blocked("The checklist's step has the motors now");
    }
    if (!MotorRules.mayRun()) {
      return blocked(MotorRules.toDoFirst(buttons(page)));
    }
    if (owner.isLost()) {
      stop("Something else stopped it");
    }
    var inTheWay = owner.take();
    if (!inTheWay.isEmpty()) {
      return blocked(inTheWay);
    }
    press(page, now);
    owner.move(m_running == null ? null : m_running.m_motion);
    return says(page);
  }

  private static List<ControllerButton> buttons(Page page) {
    return page.m_controls.stream().map(control -> control.m_button).toList();
  }

  private void press(Page page, double now) {
    var there = page.m_controls.stream().filter(each -> each.m_button.isConnected()).collect(Collectors.toSet());
    var pressed = there.stream().filter(each -> each.m_button.isPressed()).collect(Collectors.toSet());
    var fresh =
        page.m_controls.stream().filter(each -> pressed.contains(each) && !m_down.contains(each)).toList();
    // A controller plugged back in starts nothing either.
    m_down = new HashSet<>(page.m_controls);
    m_down.removeAll(there);
    m_down.addAll(pressed);
    var running = m_running;
    if (running == null) {
      if (!fresh.isEmpty()) {
        m_running = fresh.getFirst();
        m_ranFrom = now;
        m_whyStopped = "";
        m_failures.clear(about(page, m_running));
      }
      return;
    }
    var failure = page.m_owner.failure();
    if (!there.contains(running)) {
      stop("Its controller was unplugged");
    } else if (running.isToggle() ? fresh.contains(running) : !pressed.contains(running)) {
      stop("");
    } else if (failure != null) {
      var why = "its command failed: " + Failures.words(failure);
      m_failures.tell(about(page, running), about(page, running) + " stopped: " + why);
      stop(running.m_title + ": " + why);
    } else if (page.m_owner.isFinished()) {
      stop(running.m_title + ": done");
    } else if (now - m_ranFrom >= running.m_limit) {
      stop("Stopped after " + Texts.number(running.m_limit) + " s");
    }
  }

  private static String about(Page page, Control control) {
    return page.m_title + ", \"" + control.m_title + "\"";
  }

  private Map<String, Object> says(Page page) {
    var others = page.m_owner.others();
    var also = others.isEmpty() ? "" : "Also started: " + String.join(", ", others);
    if (m_running != null) {
      var does = (m_running.isToggle() ? "Press " : "Let go of ") + m_running.m_button + " to stop";
      var state = state("running", m_running.m_title + ". " + does, also);
      state.put("running", page.m_controls.indexOf(m_running));
      return state;
    }
    var plug = String.join(" and ", MotorRules.unplugged(buttons(page)));
    var there = page.m_controls.stream().filter(each -> each.m_button.isConnected()).toList();
    var held = there.stream().filter(m_down::contains).findFirst();
    if (held.isPresent()) {
      return state("blocked", m_whyStopped, "Let go of " + held.get().m_button + " first", also);
    }
    if (there.isEmpty()) {
      return state("blocked", m_whyStopped, "Plug in " + plug);
    }
    return state(
        "ready",
        m_whyStopped.isEmpty() ? "Ready: the buttons work now" : m_whyStopped,
        plug.isEmpty() ? "" : "Plug in " + plug + " for the rest",
        also);
  }

  private Map<String, Object> blocked(String why) {
    release();
    // One held through this starts nothing afterwards.
    m_down = new HashSet<>(m_up.m_controls);
    m_whyStopped = "";
    return state("blocked", why);
  }

  private Map<String, Object> state(String phase, String... says) {
    var state = new LinkedHashMap<String, Object>();
    state.put("page", m_up.m_id);
    state.put("phase", phase);
    state.put("message", Stream.of(says).filter(each -> !each.isEmpty()).collect(Collectors.joining(". ")));
    return state;
  }

  private void stop(String why) {
    m_running = null;
    m_whyStopped = why;
  }

  /** Stops, and gives the subsystems back to the robot's own commands. */
  void release() {
    m_running = null;
    if (m_up != null) {
      m_up.m_owner.release();
      m_failures.check(m_up.m_owner);
    }
  }
}
