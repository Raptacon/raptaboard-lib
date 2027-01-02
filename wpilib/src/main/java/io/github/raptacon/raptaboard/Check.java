package io.github.raptacon.raptaboard;

/**
 * How the robot decides that a step worked. {@link Checks} has the ready-made ones, and most teams never need their
 * own.
 *
 * <p>Your own is a function that starts a try, and a try is a function that looks at the robot once per loop until it
 * knows:
 *
 * <pre>{@code
 * Check warm = () -> look -> {
 *   double now = motor.getTemperature();
 *   if (now >= 30) return Progress.pass(now + " °C");
 *   if (look.last()) return Progress.fail(now + " °C", "It never warmed up");
 *   return Progress.waiting("Waiting for the motor to warm up");
 * };
 * }</pre>
 */
@FunctionalInterface
public interface Check {
  /** One try, from when the step opens until it's decided. */
  @FunctionalInterface
  interface Try {
    /**
     * Looks once.
     *
     * @param look the time, and what the operator said
     * @return what to do now, or how it went
     */
    Progress look(Look look);
  }

  /**
   * Starts a try. The outer function runs each time the step opens, so each try starts fresh.
   *
   * @return the try
   */
  Try begin();

  /**
   * What it reads, for the dashboard to show on its step.
   *
   * @return the reading, or null for none
   */
  default Reading reading() {
    return null;
  }

  /**
   * Whether it goes on until the operator answers, so that its step has to have a question.
   *
   * @return whether it needs one
   */
  default boolean needsAsk() {
    return false;
  }
}
