package io.github.raptacon.raptaboard;

import java.util.LinkedHashMap;
import java.util.Locale;
import java.util.Map;

/**
 * The robot's part of a checklist: the check or the motors of the one step that's open, from when raptaboard opens it
 * until it's decided. raptaboard keeps the run: which step is next, every result, skips and retries.
 *
 * <p>It knows nothing about NetworkTables or commands. Time comes in as an argument.
 */
final class OpenStep {
  private enum Phase {
    WAITING,
    /** For the operator's answer, to go on with the check. */
    ASKING,
    /** Its motors can't run yet. */
    BLOCKED,
    /** Its motors run once the button is pressed. */
    READY,
    RUNNING,
    DONE
  }

  final Step.Decided<?> m_step;

  /** What the robot's own check or command failed with, if that decided it. Empty if not. */
  String m_error = "";

  private final Failures m_failures;
  private Check.Try m_try;
  private Phase m_phase = Phase.WAITING;
  private String m_message = "";
  private Progress m_found;
  private double m_waited;
  private double m_looked;
  private boolean m_answered;

  /** Whether the check still looks. */
  private boolean m_looking;

  /** A button that's already down doesn't start a motor: it has to be let go first. */
  private boolean m_armed;

  private boolean m_on;
  private boolean m_wasPressed;
  private double m_ranFrom;
  private String m_whyStopped = "";
  private String m_checkSays = "";

  /** What the check found, while the motors run on for the operator to look. */
  private Progress m_seen;

  OpenStep(Step.Decided<?> step, double now, Failures failures) {
    m_step = step;
    m_failures = failures;
    m_looked = now;
    if (step instanceof Step.Run) {
      m_phase = Phase.BLOCKED;
    } else {
      begin();
    }
  }

  /** Whether it's decided. */
  boolean isDone() {
    return m_phase == Phase.DONE;
  }

  /** Whether the step's motors may run now. */
  boolean isMoving() {
    return m_phase == Phase.RUNNING;
  }

  /** How it's going, as raptaboard gets it (its schemas/robot/step.schema.json). */
  Map<String, Object> says() {
    var says = new LinkedHashMap<String, Object>();
    says.put("phase", m_phase.name().toLowerCase(Locale.ROOT));
    if (!m_message.isEmpty()) {
      says.put("message", m_message);
    }
    if (m_found != null) {
      says.put("passed", m_found.m_passed);
      if (!m_found.m_measured.isEmpty()) {
        says.put("measured", m_found.m_measured);
      }
      if (!m_found.m_reason.isEmpty() && !m_found.m_passed) {
        says.put("reason", m_found.m_reason);
      }
      var reads = reads();
      if (!reads.isEmpty()) {
        says.put("reads", reads);
      }
    }
    return says;
  }

  /** What the check's sensor reads now, as it may go on after the check has passed. */
  private String reads() {
    try {
      var reading = m_step.reading();
      return reading == null ? "" : reading.amount();
    } catch (Exception e) {
      return ""; // It worked when the check looked.
    }
  }

  /**
   * One loop.
   *
   * @param now the time, seconds
   * @param answered whether the operator said yes to what the check asked
   * @param hands for a step that runs motors, its button and whether they can run; null for any other
   */
  void update(double now, boolean answered, Hands hands) {
    if (isDone()) {
      return;
    }
    if (m_step instanceof Step.Run run) {
      m_looked = now;
      runMotors(run, now, hands);
      return;
    }
    if (answered && m_phase == Phase.ASKING) {
      // It carries on from here.
      m_answered = true;
      m_phase = Phase.WAITING;
      m_message = "";
    }
    // Waiting for an answer doesn't use up the step's time.
    boolean waiting = m_phase == Phase.WAITING;
    if (waiting) {
      m_waited += now - m_looked;
    }
    m_looked = now;
    double limit = m_step.limitSeconds();
    boolean last = limit > 0 && m_waited >= limit && waiting;
    look(new Look(now, m_answered, last));
    if (last && m_phase == Phase.WAITING) {
      decide(Progress.fail("", "Took longer than " + Texts.number(limit) + " s"));
    }
  }

  /** One loop of a step that runs motors and isn't decided yet. */
  private void runMotors(Step.Run run, double now, Hands hands) {
    if (isMoving() && !hands.failed().isEmpty()) {
      broke("The command failed: " + hands.failed());
      return;
    }
    if (hands.stopped() || !hands.blocked().isEmpty()) {
      if (isMoving() && m_seen != null) {
        decide(m_seen);
        return;
      }
      if (isMoving() && hands.stopped()) {
        m_whyStopped = "Something else stopped it. ";
      }
      m_looking = false;
      m_armed = false;
      m_on = false;
      m_phase = Phase.BLOCKED;
      m_message = hands.blocked();
      if (!hands.blocked().isEmpty()) {
        m_whyStopped = "";
        return;
      }
    }
    if (!m_armed) {
      m_wasPressed = hands.pressed();
      m_armed = !hands.pressed();
      if (hands.pressed()) {
        m_phase = Phase.BLOCKED;
        m_message = m_whyStopped + "Let go of " + run.m_button + " first";
        return;
      }
    }
    if (!run.isToggle()) {
      m_on = hands.pressed();
    } else if (hands.pressed() && !m_wasPressed) {
      m_on = !m_on;
    }
    m_wasPressed = hands.pressed();

    if (m_on && !isMoving()) {
      start(now);
    } else if (m_on) {
      goOn(now);
    } else if (isMoving()) {
      letGo(now);
    }
    if (isDone()) {
      return;
    }
    var also = hands.also().isEmpty() ? "" : "\nAlso started: " + String.join(", ", hands.also());
    if (isMoving()) {
      m_message = whileRunning(run) + also;
    } else {
      m_phase = Phase.READY;
      m_message = m_whyStopped + (run.isToggle() ? "Press " : "Hold ") + run.m_button + " to start" + also;
    }
  }

  private void start(double now) {
    m_phase = Phase.RUNNING;
    m_ranFrom = now;
    m_whyStopped = "";
    m_checkSays = "";
    m_seen = null;
    if (m_step.m_check != null) {
      begin();
      noteWhatItSays();
    }
  }

  /** The motors run: looks at the check and the time. */
  private void goOn(double now) {
    double limit = m_step.limitSeconds();
    boolean last = now - m_ranFrom >= limit;
    if (m_looking) {
      // The question is answered once the motors have stopped, so a check that asks is told yes.
      look(new Look(now, true, last));
      noteWhatItSays();
    }
    if (!last || isDone()) {
      return;
    }
    var time = Texts.number(limit) + " s";
    if (m_seen != null) {
      decide(m_seen);
    } else if (m_step.m_check == null) {
      decide(Progress.pass("ran for " + time));
    } else {
      decide(Progress.fail("", "Took longer than " + time));
    }
  }

  private void letGo(double now) {
    if (m_step.m_check == null) {
      decide(Progress.pass(String.format(Locale.ROOT, "ran for %.1f s", now - m_ranFrom)));
    } else if (m_seen != null) {
      decide(m_seen);
    } else {
      m_looking = false;
      m_phase = Phase.READY;
      m_whyStopped = "Stopped before it was done. ";
    }
  }

  /** What to tell the operator while the motors run. */
  private String whileRunning(Step.Run run) {
    var button = run.m_button;
    if (m_seen == null && m_step.m_check != null) {
      var keep = run.isToggle() ? "Press " + button + " to stop" : "Keep holding " + button;
      return m_checkSays.isEmpty() ? keep : keep + ". " + m_checkSays;
    }
    // Their turn: the question now, so they know what to look at, and the answer once it has stopped.
    var found =
        m_seen == null || m_seen.m_measured.isEmpty() ? "" : "The robot saw " + m_seen.m_measured + ". ";
    var keep = run.isToggle() ? "Leave it running" : "Keep holding " + button;
    var answer = run.isToggle() ? "Press " + button + " to stop it and answer" : "Let go to answer";
    return found + keep + " and look:\n" + m_step.m_ask + "\n" + answer;
  }

  /** The check says what to do through the phase and message, which are the motors' while they run. */
  private void noteWhatItSays() {
    if (m_looking) {
      m_checkSays = m_message;
      m_phase = Phase.RUNNING;
    }
  }

  /** Starts a try of the check, and looks once. */
  private void begin() {
    m_try = null;
    m_looking = true;
    look(new Look(m_looked, false, false));
  }

  private void look(Look look) {
    Progress says;
    try {
      if (m_try == null) {
        m_try = m_step.m_check.begin();
      }
      says = m_try.look(look);
      if (says == null) {
        throw new IllegalStateException("it returned null");
      }
    } catch (Exception e) {
      if (m_failures.strict()) {
        throw new IllegalStateException(
            "The check of the step \"" + m_step.m_title + "\" (" + m_step.m_id + ") fails", e);
      }
      // It must not stop the robot's code.
      broke("The check failed: " + Failures.words(e));
      return;
    }
    switch (says.m_kind) {
      case DONE -> found(says);
      case WAITING -> {
        m_phase = Phase.WAITING;
        m_message = says.m_message;
      }
      case ASKING -> {
        if (m_step.verdict() == Verdict.ROBOT) {
          m_answered = true; // There's no question on the step.
        } else if (!m_answered) {
          m_phase = Phase.ASKING;
          m_message = says.m_message;
        }
      }
    }
  }

  /** The check is finished. With motors running, the operator may have yet to look. */
  private void found(Progress found) {
    var verdict = m_step.verdict();
    if (isMoving() && (verdict == Verdict.OPERATOR || verdict == Verdict.BOTH && found.m_passed)) {
      // The robot is content: the motors run on until the operator lets go.
      m_looking = false;
      m_seen = found;
      return;
    }
    decide(found);
  }

  private void broke(String error) {
    m_error = error;
    decide(Progress.fail("", error));
  }

  private void decide(Progress found) {
    m_looking = false;
    m_found = found;
    m_phase = Phase.DONE;
    m_message = "";
  }
}
