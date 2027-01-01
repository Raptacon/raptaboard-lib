package io.github.raptacon.raptaboard;

import java.util.HashMap;
import java.util.HashSet;
import java.util.Map;
import java.util.Set;
import org.wpilib.driverstation.DriverStationErrors;
import org.wpilib.framework.RobotBase;
import org.wpilib.util.Alert;

/**
 * What happens when one of the robot's own functions fails while it runs: a sensor that can't be read, for example.
 *
 * <p>In tests and the simulator the exception stops the program, as any other. On a robot the rest goes on, and an
 * alert and a Driver Station message say what failed. That's only for what fails while running: a page or checklist
 * that can't be right is an ordinary exception everywhere.
 */
class Failures {
  private final Map<String, Alert> m_alerts = new HashMap<>();
  private final Set<String> m_said = new HashSet<>();

  /** Whether a failure stops the program: everywhere but on a real robot. */
  boolean strict() {
    return !RobotBase.isReal();
  }

  /**
   * Says that something fails. The alert stays until {@link #clear}; the Driver Station is told once.
   *
   * @param about what it's about; it has one alert, with the newest text
   * @param text the message
   */
  void tell(String about, String text) {
    var alert = m_alerts.get(about);
    if (alert == null) {
      alert = new Alert(text, Alert.Level.MEDIUM);
      alert.set(true);
      m_alerts.put(about, alert);
    } else {
      alert.setText(text);
    }
    // One that comes and goes, such as a loose wire, would fill the Driver Station.
    if (m_said.add(about)) {
      DriverStationErrors.reportError("raptaboard: " + text, true);
    }
  }

  /** It works now. */
  void clear(String about) {
    var alert = m_alerts.remove(about);
    if (alert != null) {
      alert.close();
    }
  }

  /** In tests and the simulator, stops the program with what a command failed with. On a robot, does nothing. */
  void check(MotorOwner owner) {
    if (strict() && owner.failure() != null) {
      throw owner.failure();
    }
  }

  /** What an exception says, with its name. */
  static String words(Exception error) {
    var name = error.getClass().getSimpleName();
    return error.getMessage() == null ? name : name + ": " + error.getMessage();
  }
}
