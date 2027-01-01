package first.robot;

import org.wpilib.command2.Command;
import org.wpilib.command2.SubsystemBase;
import org.wpilib.tunable.TunableDouble;
import org.wpilib.tunable.Tunables;

/**
 * Spins up to a speed, in rpm. Its motor is pretend, so this runs in the simulator with nothing plugged in. On a real
 * robot, the volts would go to a motor controller, and the speed would come from its encoder.
 */
public class Flywheel extends SubsystemBase {
  private final TunableDouble m_setpoint = Tunables.addDouble("Flywheel/setpoint", 2000);
  private double m_volts;
  private double m_rpm;

  public double getSpeed() {
    return m_rpm;
  }

  public Command spinAt(double rpm) {
    // Ending the command has to stop the motor. raptaboard's rules for motors rely on it.
    return runEnd(() -> control(rpm), this::stop);
  }

  public Command followSetpoint() {
    return runEnd(() -> control(m_setpoint.get()), this::stop);
  }

  private void control(double rpm) {
    m_volts = Math.clamp(rpm / 500 + (rpm - m_rpm) * 0.01, 0, 12);
  }

  private void stop() {
    m_volts = 0;
  }

  /** A pretend motor: 500 rpm for each volt, once it's up to speed. */
  @Override
  public void simulationPeriodic() {
    m_rpm += (m_volts * 500 - m_rpm) * 0.04;
  }
}
