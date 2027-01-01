package io.github.raptacon.raptaboard;

import java.util.List;
import java.util.Map;
import java.util.function.BooleanSupplier;
import org.junit.jupiter.api.AfterEach;
import org.junit.jupiter.api.BeforeEach;
import org.wpilib.command2.Command;
import org.wpilib.command2.CommandScheduler;
import org.wpilib.command2.FunctionalCommand;
import org.wpilib.command2.SubsystemBase;
import org.wpilib.driverstation.Gamepad;
import org.wpilib.driverstation.RobotState;
import org.wpilib.hardware.hal.HAL;
import org.wpilib.hardware.hal.RobotMode;
import org.wpilib.simulation.DriverStationSim;
import org.wpilib.simulation.GamepadSim;

/** Gives each test WPILib's real command scheduler, and a simulated Driver Station with one controller. */
// Tests written by Claude.
abstract class MotorTables extends Tables {
  static final double LOOP = 0.02;

  /** Its motor does what the command that runs says, and nothing after that. */
  static final class Mechanism extends SubsystemBase {
    String m_output = "nothing";
    private int m_left;

    Mechanism(String name) {
      super(name);
      setDefaultCommand(go("default"));
    }

    Command go(String output) {
      return go(output, () -> false);
    }

    /** One that ends by itself. */
    Command goFor(String output, int loops) {
      return go(output, () -> m_left <= 0).beforeStarting(() -> m_left = loops).withName(output);
    }

    private Command go(String output, BooleanSupplier done) {
      var command =
          new FunctionalCommand(
              () -> {},
              () -> {
                m_output = output;
                m_left--;
              },
              interrupted -> m_output = "stopped",
              done,
              this);
      command.setName(output);
      return command;
    }
  }

  CommandScheduler m_scheduler;
  GamepadSim m_pad;
  Raptaboard m_rb;

  /** Whether the robot's code calls update. */
  boolean m_updates = true;

  @BeforeEach
  void startRobot() {
    HAL.initialize();
    RobotState.observeUserProgramStarting();
    DriverStationSim.resetData();
    DriverStationSim.setDsAttached(true);
    m_scheduler = CommandScheduler.getInstance();
    m_scheduler.enable();
    m_pad = new GamepadSim(0);
    for (var button : List.of("down", "right", "up")) {
      press(button, false);
    }
    plugIn(true);
  }

  @AfterEach
  void stopRobot() {
    m_scheduler.cancelAll();
    m_scheduler.unregisterAllSubsystems();
    m_scheduler.clearComposedCommands();
    m_scheduler.getDefaultButtonLoop().clear();
    DriverStationSim.resetData();
    DriverStationSim.notifyNewData();
  }

  /** What TimedRobot does each loop, in the order the docs say. */
  void loop() {
    m_now += LOOP;
    DriverStationSim.notifyNewData();
    m_scheduler.run();
    if (m_updates) {
      m_rb.update();
    }
  }

  void loops(int count) {
    for (int i = 0; i < count; i++) {
      loop();
    }
  }

  void waitFor(double seconds) {
    loops((int) Math.round(seconds / LOOP));
  }

  /** Enabled, off the field. */
  void mode(RobotMode mode) {
    mode(mode, true, false);
  }

  void mode(RobotMode mode, boolean enabled, boolean fms) {
    DriverStationSim.setRobotMode(mode);
    DriverStationSim.setFmsAttached(fms);
    DriverStationSim.setEnabled(enabled);
    loops(2);
  }

  void plugIn(boolean there) {
    m_pad.setButtonsAvailable(there ? 0x7FFF : 0);
    m_pad.setAxesAvailable(there ? 0x3F : 0);
    m_pad.setPOVsAvailable(there ? 1 : 0);
  }

  void press(String button, boolean down) {
    switch (button) {
      case "down" -> m_pad.setFaceDownButton(down);
      case "right" -> m_pad.setFaceRightButton(down);
      case "up" -> m_pad.setFaceUpButton(down);
      default -> throw new IllegalArgumentException(button);
    }
  }

  static ControllerButton a() {
    return ControllerButton.of(0, Gamepad.Button.FACE_DOWN);
  }

  /** A command that fails while it runs. */
  static Command bad(Mechanism mechanism, List<Boolean> ends) {
    return new FunctionalCommand(
        () -> {},
        () -> {
          mechanism.m_output = "bad";
          throw new IllegalStateException("no such motor");
        },
        interrupted -> {
          mechanism.m_output = "stopped";
          ends.add(interrupted);
        },
        () -> false,
        mechanism);
  }

  /** The phase and message of what the robot says on a topic. */
  List<Object> says(String topic) {
    var says = read(topic);
    return List.of(says.getOrDefault("phase", ""), says.getOrDefault("message", ""));
  }

  static Map<?, ?> firstOf(Object list) {
    return (Map<?, ?>) ((List<?>) list).getFirst();
  }

  /** Holds A, on controller 0. */
  void hold(boolean down) {
    press("down", down);
    loops(2);
  }
}
