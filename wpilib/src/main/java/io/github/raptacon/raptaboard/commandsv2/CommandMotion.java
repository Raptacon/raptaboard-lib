package io.github.raptacon.raptaboard.commandsv2;

import io.github.raptacon.raptaboard.Motion;
import io.github.raptacon.raptaboard.MotorOwner;
import java.util.List;
import org.wpilib.command2.Command;
import org.wpilib.command2.Subsystem;

/** A command that raptaboard runs, and what to own besides its own subsystems. */
record CommandMotion(Command command, List<Subsystem> alsoOwn) implements Motion {
  @Override
  public MotorOwner newOwner(String name) {
    return new CommandOwner(name);
  }
}
