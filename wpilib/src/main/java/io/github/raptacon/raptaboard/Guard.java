package io.github.raptacon.raptaboard;

/**
 * What must not happen while a check goes on, for {@link Checks#checkWhile} and {@link Checks#watchUntilDone}. {@link
 * Checks} has the ready-made ones.
 *
 * <p>Your own is a function that starts a try, and a try is a function that looks once per loop:
 *
 * <pre>{@code
 * Guard enoughBattery = () -> now -> {
 *   double volts = RobotController.getBatteryVoltage();
 *   return volts < 10 ? "Battery at " + volts + " V" : "";
 * };
 * }</pre>
 */
@FunctionalInterface
public interface Guard {
  /** One try, from when the step opens until it's decided. */
  @FunctionalInterface
  interface Try {
    /**
     * Looks once.
     *
     * @param now the time, seconds
     * @return what's wrong, or empty
     */
    String look(double now);
  }

  /**
   * Starts a try. It runs each time the step opens, so each try starts fresh.
   *
   * @return the try
   */
  Try begin();
}
