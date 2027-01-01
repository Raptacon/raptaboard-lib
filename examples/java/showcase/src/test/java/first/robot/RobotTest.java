package first.robot;

import org.junit.jupiter.api.Test;
import org.wpilib.hardware.hal.HAL;

/** Starts the robot's code, so that a mistake in a page or checklist is found here and not on the robot. */
// Tests written by Claude.
class RobotTest {
  @Test
  void itStarts() {
    HAL.initialize();
    try (var robot = new Robot()) {
      robot.robotPeriodic();
    }
  }
}
