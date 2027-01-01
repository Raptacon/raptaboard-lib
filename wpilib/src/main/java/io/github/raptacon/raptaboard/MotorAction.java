package io.github.raptacon.raptaboard;

/**
 * Something that runs motors, for a checklist's step or a page's button. It needs no command
 * framework; {@code commandsv2.Motions.motion} makes one of a command.
 */
public interface MotorAction {
  /** Starts it. */
  void start();

  /** Goes on with it, once per loop. */
  void loop();

  /**
   * Whether it's done by itself.
   *
   * @return true once it's done
   */
  boolean isFinished();

  /**
   * Stops the motors.
   *
   * @param interrupted whether it was stopped before it was done
   */
  void end(boolean interrupted);
}
