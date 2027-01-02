package first.robot;

import static io.github.raptacon.raptaboard.Checks.beamBreak;
import static io.github.raptacon.raptaboard.Checks.canWiring;
import static io.github.raptacon.raptaboard.Checks.seen;
import static io.github.raptacon.raptaboard.Checks.within;
import static io.github.raptacon.raptaboard.Widgets.choice;
import static io.github.raptacon.raptaboard.Widgets.choices;
import static io.github.raptacon.raptaboard.Widgets.step;
import static io.github.raptacon.raptaboard.Widgets.checkbox;
import static io.github.raptacon.raptaboard.Widgets.chooser;
import static io.github.raptacon.raptaboard.Widgets.gauge;
import static io.github.raptacon.raptaboard.Widgets.graph;
import static io.github.raptacon.raptaboard.Widgets.light;
import static io.github.raptacon.raptaboard.Widgets.line;
import static io.github.raptacon.raptaboard.Widgets.slider;
import static io.github.raptacon.raptaboard.commandsv2.Motions.motion;

import io.github.raptacon.raptaboard.Checklist;
import io.github.raptacon.raptaboard.ControllerButton;
import io.github.raptacon.raptaboard.Hint;
import io.github.raptacon.raptaboard.Page;
import io.github.raptacon.raptaboard.Raptaboard;
import io.github.raptacon.raptaboard.When;
import org.wpilib.driverstation.Gamepad.Button;
import org.wpilib.driverstation.RobotState;
import org.wpilib.hardware.bus.CANPort;

/** Everything the showcase puts on the dashboard: one page, two checklists and the menus. */
final class Dashboard {
  /** The controller's number in the Driver Station. */
  static final int OPERATOR = 0;

  private static final String SETPOINT = "/Tunables/Flywheel/setpoint";
  private static final ControllerButton A = ControllerButton.of(OPERATOR, Button.FACE_DOWN);

  private Dashboard() {}

  /** Sliders, a graph, Stream Deck keys, and a button that spins the flywheel while this page is open. */
  static Page flywheelPage(Raptaboard rb, Flywheel flywheel, Feeder feeder) {
    var speed = rb.publish("Flywheel/speed", flywheel::getSpeed).unit("rpm");
    var feeding = rb.publish("Feeder/running", feeder::isRunning);

    var page = new Page("flywheel", "Flywheel");
    page.row(graph(speed, line(SETPOINT, "Wanted")).title("Speed").size(6, 3), gauge(speed, 0, 6000));
    page.row(slider(SETPOINT, 0, 6000).title("Wanted speed"), light(feeding).title("Feeder"));
    page.deck(
        choices(SETPOINT, choice("Slow", 1000), choice("Fast", 4000)),
        step(SETPOINT, 100, 0, 6000),
        step(SETPOINT, -100, 0, 6000));
    // Only in Utility mode, and only while A is held. The library sees to both.
    page.control("Spin at the wanted speed", motion(flywheel.followSetpoint()), A, 60);
    // This one is the robot's own button, bound in Robot.java. The page only says what it does.
    page.hint("Feed a ball", Button.RIGHT_BUMPER, OPERATOR).how(Hint.How.HOLD);
    return page;
  }

  /** For after the feeder was repaired. */
  static Checklist feederList(Feeder feeder) {
    var list = new Checklist("feeder", "Feeder").when(When.REPAIR);
    list.watch("beam", "Block the feeder's beam", beamBreak(feeder::isBlocked))
        .text("Put a hand in the feeder, and take it out again.")
        .ask("Does the light say broken?");
    // Any new error on the bus fails it. The operator says when they're done.
    list.watch("wires", "Move the feeder's CAN wires", canWiring(CANPort.CAN_S0))
        .text("One section at a time, and the plugs.")
        .ask("Did you move them all?");
    list.run("feed", "Run the feeder", motion(feeder.feed()), A, 10).ask("Do the wheels turn inwards?");
    return list;
  }

  /** One of every kind of step. */
  static Checklist afterMatchList(Flywheel flywheel, Checklist feeder, Page page) {
    var list =
        new Checklist("after-match", "After a match").when(When.MATCH).text("Put the robot on its stand first.");
    list.enter("battery", "Battery's resting voltage").unit("V").range(0, 15);
    list.confirm("bumpers", "Bumpers are tight").text("Pull on each corner.");
    list.sublist(feeder);
    list.watch("enable", "Enable the robot in Utility mode", seen(RobotState::isUtilityEnabled));
    list.run("spin", "Spin the flywheel to 2000 rpm", motion(flywheel.spinAt(2000)), A, 20)
        .check(within(flywheel::getSpeed, 2000, 50).forTime(1).unit("rpm"))
        // With a question, it spins on after the check has passed, until A is let go: time to look at the graph.
        .ask("Did the speed settle at 2000 rpm without swinging?")
        .page(page);
    return list;
  }

  /** What people want whatever tab is open. */
  static void addMenus(Raptaboard rb) {
    rb.menu("Auto", chooser("/Tunables/Auto").hint("What autonomous runs"));
    rb.menu("Slow driving", checkbox("/Tunables/Slow driving"));
  }
}
