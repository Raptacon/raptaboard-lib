package first.robot;

import org.wpilib.framework.RobotBase;

/** Starts the robot. */
public final class Main {
  private Main() {}

  public static void main(String... args) {
    RobotBase.startRobot(Robot::new);
  }
}
