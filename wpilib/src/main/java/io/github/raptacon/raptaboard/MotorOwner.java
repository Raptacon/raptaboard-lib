package io.github.raptacon.raptaboard;

import java.util.List;

/**
 * Has the subsystems of one step or page while it's up, keeps everything else off them, and runs a {@link Motion} only
 * when told to.
 *
 * <p>Only a part of this library for another command framework implements it. {@code conformance/motors.json} says what
 * it has to do.
 */
public interface MotorOwner {
  /**
   * Takes a motion in. From here it only runs in this one. Its subsystems are owned too.
   *
   * @param motion the motion
   * @throws IllegalArgumentException if it's already used somewhere else, or is of another kind
   */
  void add(Motion motion);

  /**
   * Chooses what runs whenever nothing else is told to.
   *
   * @param motion a motion that was added
   */
  void setIdle(Motion motion);

  /**
   * Takes the subsystems, if it doesn't have them yet.
   *
   * @return why it can't, for the operator, or empty if it has them
   */
  String take();

  /**
   * Whether something else took the subsystems away since {@link #take}, such as a "cancel all" button.
   *
   * @return true until they're taken again or given back
   */
  boolean isLost();

  /**
   * Says what may run. It's said again every loop, and when it no longer is, the motors stop.
   *
   * @param motion a motion that was added, or null to stop
   */
  void move(Motion motion);

  /**
   * Whether the motion it's told to run has ended by itself.
   *
   * @return true once it has; it isn't started again until something else, or nothing, was told to run
   */
  boolean isFinished();

  /**
   * What the last motion failed with. Its motors were stopped, and it isn't started again until something else, or
   * nothing, was told to run.
   *
   * @return the exception, or null if it ran as it should
   */
  RuntimeException failure();

  /**
   * The robot's other commands that started while a motion ran here, since the subsystems were taken.
   *
   * @return their names
   */
  List<String> others();

  /** Stops, and gives the subsystems back to the robot's own commands. Does nothing if it has none. */
  void release();
}
