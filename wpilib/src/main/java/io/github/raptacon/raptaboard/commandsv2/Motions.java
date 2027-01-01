package io.github.raptacon.raptaboard.commandsv2;

import io.github.raptacon.raptaboard.Motion;
import java.util.List;
import org.wpilib.command2.Command;
import org.wpilib.command2.Subsystem;

/** Commands v2 for raptaboard. The only package here that needs it. */
public final class Motions {
  private Motions() {}

  /**
   * Hands a command to raptaboard, to run its motors from a checklist's step or a page's button. <b>Ending the command
   * must stop the motors.</b>
   *
   * <p>While the step or page is up it owns the command's subsystems: their default commands and normal buttons do
   * nothing. The robot's command scheduler has to be running.
   *
   * @param command the command, made for this use only, with its subsystem as a requirement, as usual
   * @param alsoOwn any other subsystems that must stay still meanwhile. The rest go on as your robot code has it,
   *     with their default commands
   * @return what a step or a page's button runs
   * @throws IllegalArgumentException if the command has no subsystem
   */
  public static Motion motion(Command command, Subsystem... alsoOwn) {
    if (command.getRequirements().isEmpty()) {
      throw new IllegalArgumentException(
          "The command \""
              + command.getName()
              + "\" has no subsystem, so nothing would keep other commands off it.");
    }
    return new CommandMotion(command, List.of(alsoOwn));
  }
}
