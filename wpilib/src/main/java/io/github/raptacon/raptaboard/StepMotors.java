package io.github.raptacon.raptaboard;

import java.util.List;

/** Runs the motors of the checklist's step that's up, and keeps everything else off them. */
final class StepMotors {
  private final Failures m_failures;
  private final Runnable m_giveWay;
  private MotorOwner m_up;

  /**
   * @param giveWay called every loop that a step is up, before it takes its subsystems: a page's controls let go
   */
  StepMotors(Failures failures, Runnable giveWay) {
    m_failures = failures;
    m_giveWay = giveWay;
  }

  /** Takes the step's subsystems if they aren't ours yet, and reads its button. */
  Hands look(Step.Run step) {
    var owner = step.owner();
    if (m_up != owner) {
      release();
      m_up = owner;
    }
    m_giveWay.run();
    m_failures.check(owner);
    var button = step.m_button;
    var first = MotorRules.toDoFirst(List.of(button));
    if (!MotorRules.mayRun()) {
      release();
      return Hands.blocked(first);
    }
    boolean lost = owner.isLost();
    var inTheWay = owner.take();
    if (!inTheWay.isEmpty()) {
      return Hands.blocked(inTheWay);
    }
    if (!first.isEmpty()) {
      return Hands.blocked(first);
    }
    var failure = owner.failure();
    return new Hands(
        button.isPressed(), "", lost, List.copyOf(owner.others()), failure == null ? "" : Failures.words(failure));
  }

  /**
   * Does what the step decided, every loop.
   *
   * @param step the step that's up, or null
   * @param moving whether its motors may run
   */
  void follow(Step.Run step, boolean moving) {
    if (step == null || step.owner() != m_up) {
      release();
      return;
    }
    m_up.move(moving ? step.m_motion : null);
  }

  /** Stops, and gives the subsystems back to the robot's own commands. */
  void release() {
    var up = m_up;
    m_up = null;
    if (up != null) {
      up.release();
      m_failures.check(up);
    }
  }
}
