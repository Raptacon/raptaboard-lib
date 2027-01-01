package first.robot;

import org.wpilib.command2.Command;
import org.wpilib.command2.SubsystemBase;
import org.wpilib.hardware.discrete.DigitalInput;

/** Pushes a ball into the flywheel, past a beam break sensor on DIO 0. Its motor is pretend too. */
public class Feeder extends SubsystemBase {
  private final DigitalInput m_beam = new DigitalInput(0);
  private boolean m_running;

  public boolean isBlocked() {
    // The sensor reads false when something is in the beam.
    return !m_beam.get();
  }

  public boolean isRunning() {
    return m_running;
  }

  public Command feed() {
    return startEnd(() -> m_running = true, () -> m_running = false);
  }
}
