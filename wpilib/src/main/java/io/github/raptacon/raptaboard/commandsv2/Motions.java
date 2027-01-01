package io.github.raptacon.raptaboard.commandsv2;

import io.github.raptacon.raptaboard.MotorAction;
import org.wpilib.command2.Command;

/** Commands v2 for raptaboard. The only package here that needs it. */
public final class Motions {
  private Motions() {}

  /**
   * Hands a command to raptaboard, to run its motors.
   *
   * @param command the command, made for this use only
   * @return what a step or a page's button runs
   */
  public static MotorAction motion(Command command) {
    return new MotorAction() {
      @Override
      public void start() {
        command.initialize();
      }

      @Override
      public void loop() {
        command.execute();
      }

      @Override
      public boolean isFinished() {
        return command.isFinished();
      }

      @Override
      public void end(boolean interrupted) {
        command.end(interrupted);
      }
    };
  }
}
