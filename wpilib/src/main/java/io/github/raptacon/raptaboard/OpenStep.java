package io.github.raptacon.raptaboard;

import java.util.LinkedHashMap;
import java.util.Locale;
import java.util.Map;

/**
 * The robot's part of a checklist: the check of the one step that's open, from when raptaboard opens it until it's
 * decided. raptaboard keeps the run: which step is next, every result, skips and retries.
 *
 * <p>It knows nothing about NetworkTables. Time comes in as an argument.
 */
final class OpenStep {
  private enum Phase {
    WAITING,
    ASKING,
    DONE
  }

  final Step.Watch m_step;

  /** What the robot's own check failed with, if that decided it. Empty if not. */
  String m_error = "";

  private final Failures m_failures;
  private Check.Try m_try;
  private Phase m_phase = Phase.WAITING;
  private String m_message = "";
  private Progress m_found;
  private double m_waited;
  private double m_looked;
  private boolean m_answered;

  OpenStep(Step.Watch step, double now, Failures failures) {
    m_step = step;
    m_failures = failures;
    m_looked = now;
    look(new Look(now, false, false));
  }

  /** Whether it's decided. */
  boolean isDone() {
    return m_phase == Phase.DONE;
  }

  /** How it's going, as raptaboard gets it (its schemas/checkout/step.schema.json). */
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
      var reading = m_step.m_check.reading();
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
   */
  void update(double now, boolean answered) {
    if (isDone()) {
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
      m_error = "The check failed: " + Failures.words(e);
      decide(Progress.fail("", m_error));
      return;
    }
    switch (says.m_kind) {
      case DONE -> decide(says);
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

  private void decide(Progress found) {
    m_found = found;
    m_phase = Phase.DONE;
    m_message = "";
  }
}
