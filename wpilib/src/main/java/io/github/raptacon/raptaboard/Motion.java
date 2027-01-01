package io.github.raptacon.raptaboard;

/**
 * Something that runs motors, for {@link Checklist#run} or {@link Page#control}. {@code commandsv2.Motions.motion(command)}
 * makes one of a command.
 *
 * <p>Only a part of this library for another command framework implements it.
 */
public interface Motion {
  /**
   * Makes what keeps other commands off the subsystems of motions of this kind, and runs them.
   *
   * @param name what the step or page is called, for messages and the framework's own lists
   * @return the owner, which has no motions yet
   */
  MotorOwner newOwner(String name);
}
