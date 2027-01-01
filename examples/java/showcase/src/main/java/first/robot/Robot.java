package first.robot;

import io.github.raptacon.raptaboard.Checklist;
import io.github.raptacon.raptaboard.Elastic.Notification;
import io.github.raptacon.raptaboard.Elastic.NotificationLevel;
import io.github.raptacon.raptaboard.Page;
import io.github.raptacon.raptaboard.Raptaboard;
import org.wpilib.command2.CommandScheduler;
import org.wpilib.command2.button.CommandGamepad;
import org.wpilib.framework.TimedRobot;
import org.wpilib.tunable.Selectable;
import org.wpilib.tunable.TunableBoolean;
import org.wpilib.tunable.Tunables;

/**
 * A robot with one of everything the library does. Its flywheel and feeder are pretend, so it needs no hardware.
 *
 * <p>Start it with {@code ./gradlew run}, and connect raptaboard to the simulator. To spin the flywheel: open the
 * Flywheel page, enable the robot in Utility mode, and hold A on controller 0.
 */
public class Robot extends TimedRobot {
  final Selectable<String> auto = new Selectable<>();
  final TunableBoolean slow = Tunables.addBoolean("Slow driving", false);

  private final Flywheel flywheel = new Flywheel();
  private final Feeder feeder = new Feeder();
  private final CommandGamepad operator = new CommandGamepad(Dashboard.OPERATOR);
  private final Raptaboard rb = new Raptaboard();
  private final Page page = Dashboard.flywheelPage(rb, flywheel, feeder);
  private final Checklist afterMatch =
      Dashboard.afterMatchList(flywheel, Dashboard.feederList(feeder), page);

  public Robot() {
    operator.rightBumper().whileTrue(feeder.feed());

    auto.addDefault("Do nothing", "nothing");
    auto.add("Drive out", "drive");
    Tunables.publish("Auto", auto);

    rb.add(page);
    rb.add(afterMatch);
    Dashboard.addMenus(rb);
  }

  @Override
  public void robotPeriodic() {
    CommandScheduler.getInstance().run();
    rb.update();
  }

  @Override
  public void utilityStart() {
    rb.selectTab(page);
  }

  @Override
  public void teleopEnd() {
    rb.offer(afterMatch);
    rb.sendNotification(new Notification(NotificationLevel.INFO, "Match over", "Time for the checklist"));
  }
}
