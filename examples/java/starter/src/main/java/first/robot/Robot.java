package first.robot;

import static io.github.raptacon.raptaboard.Checks.within;
import static io.github.raptacon.raptaboard.Widgets.graph;
import static io.github.raptacon.raptaboard.Widgets.slider;

import io.github.raptacon.raptaboard.Checklist;
import io.github.raptacon.raptaboard.Page;
import io.github.raptacon.raptaboard.Raptaboard;
import io.github.raptacon.raptaboard.When;
import org.wpilib.framework.TimedRobot;
import org.wpilib.system.RobotController;
import org.wpilib.tunable.TunableDouble;
import org.wpilib.tunable.Tunables;

/**
 * The smallest useful robot: a page and a checklist for raptaboard. It needs no hardware.
 *
 * <p>Start it with {@code ./gradlew run}, or "Simulate Robot Code" in VS Code, and connect raptaboard to the simulator.
 */
public class Robot extends TimedRobot {
  /** A number that the dashboard can change. Robot code reads it with {@code topSpeed.get()}. */
  final TunableDouble topSpeed = Tunables.addDouble("Top speed", 0.5);

  private final Raptaboard rb = new Raptaboard();

  public Robot() {
    var battery = rb.publish("Battery", RobotController::getBatteryVoltage).unit("V");

    // In raptaboard, turn on "Robot pages" to see it.
    var page = new Page("driving", "Driving");
    page.row(graph(battery).size(6, 3));
    page.row(slider("/Tunables/Top speed", 0, 1));
    rb.add(page);

    // In raptaboard, press "Checklists" to start it.
    var before = new Checklist("before-match", "Before a match").when(When.MATCH);
    before.confirm("bumpers", "Bumpers are tight").text("Pull on each corner.");
    before
        .watch("battery", "The battery is charged", within(RobotController::getBatteryVoltage, 12.75, 0.75).unit("V"))
        .limit(10);
    rb.add(before);
  }

  @Override
  public void robotPeriodic() {
    rb.update();
  }
}
