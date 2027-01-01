package io.github.raptacon.raptaboard.commandsv2;

import io.github.raptacon.raptaboard.Motion;
import io.github.raptacon.raptaboard.MotorOwner;
import java.util.ArrayList;
import java.util.Collections;
import java.util.List;
import org.wpilib.command2.Command;
import org.wpilib.command2.Command.InterruptionBehavior;
import org.wpilib.command2.CommandScheduler;
import org.wpilib.driverstation.DriverStationErrors;

/**
 * Owns subsystems through the command scheduler, which gives each one command at a time. While a step or page is up, one
 * command of ours has its subsystems and refuses to be replaced: a normal button for the same subsystem does nothing,
 * and its default command stays off. The team's own command runs inside it.
 */
final class CommandOwner implements MotorOwner {
  /** If nobody calls {@link #move} any more, the motors stop after this many of the scheduler's loops. */
  private static final int LOOPS_WITHOUT_WORD = 3;

  private final CommandScheduler m_scheduler = CommandScheduler.getInstance();
  private final Holder m_holder = new Holder();
  private final List<Command> m_started = new ArrayList<>();
  private final List<String> m_others = new ArrayList<>();
  private final String m_name;
  private Command m_idle;
  private Command m_told;
  private Command m_running;

  /** The one that ended by itself or failed, which isn't started again until something else is wanted. */
  private Command m_over;

  private int m_loopsLeft;
  private boolean m_lettingGo;
  private boolean m_lost;
  private RuntimeException m_failure;

  CommandOwner(String name) {
    m_name = name;
    m_holder.setName(name);
    m_scheduler.onCommandInitialize(this::notice);
  }

  @Override
  public void add(Motion motion) {
    if (!(motion instanceof CommandMotion ours)) {
      throw new IllegalArgumentException(
          m_name + ": its motions have to come from one command framework.");
    }
    m_scheduler.registerComposedCommands(ours.command());
    m_holder.addRequirements(ours.command().getRequirements());
    m_holder.addRequirements(ours.alsoOwn());
  }

  @Override
  public void setIdle(Motion motion) {
    m_idle = ((CommandMotion) motion).command();
  }

  @Override
  public String take() {
    if (m_holder.isScheduled()) {
      return "";
    }
    m_scheduler.schedule(m_holder);
    return m_holder.isScheduled() ? "" : inTheWay();
  }

  private String inTheWay() {
    for (var subsystem : m_holder.getRequirements()) {
      var other = m_scheduler.requiring(subsystem);
      if (other != null && other.getInterruptionBehavior() == InterruptionBehavior.CANCEL_INCOMING) {
        return other.getName() + " is using the " + subsystem.getName() + ": stop it first";
      }
    }
    return "The robot's commands are turned off";
  }

  @Override
  public boolean isLost() {
    return m_lost;
  }

  @Override
  public void move(Motion motion) {
    m_told = motion == null ? null : ((CommandMotion) motion).command();
    m_loopsLeft = motion == null ? 0 : LOOPS_WITHOUT_WORD;
    // Those from this loop count too: a normal button on the same button starts its command just before we see the press.
    if (motion != null) {
      m_started.forEach(this::pointOut);
    }
    m_started.clear();
  }

  @Override
  public boolean isFinished() {
    return m_told != null && m_over == m_told;
  }

  @Override
  public RuntimeException failure() {
    return m_failure;
  }

  @Override
  public List<String> others() {
    return Collections.unmodifiableList(m_others);
  }

  @Override
  public void release() {
    m_loopsLeft = 0;
    m_lettingGo = true;
    m_holder.cancel();
    m_lettingGo = false;
    m_lost = false;
    m_started.clear();
    m_others.clear();
  }

  /** Notes the team's own commands that start: perhaps their buttons work in every mode. */
  private void notice(Command command) {
    if (m_holder.isScheduled() && !(command instanceof Holder)) {
      m_started.add(command);
    }
  }

  private void pointOut(Command command) {
    var needs = command.getRequirements();
    if (needs.isEmpty()
        || needs.stream().anyMatch(subsystem -> subsystem.getDefaultCommand() == command)
        || m_others.contains(command.getName())) {
      return;
    }
    m_others.add(command.getName());
    DriverStationErrors.reportWarning(
        command.getName()
            + " also started while raptaboard ran motors ("
            + m_name
            + "). If a button did that, make it work only in Teleop",
        false);
  }

  private void fail(RuntimeException error, String when) {
    m_failure = error;
    DriverStationErrors.reportError(
        "raptaboard: a command failed" + when + " (" + m_name + "): " + error, error.getStackTrace());
  }

  /** One loop of what it's told to run. */
  private void run() {
    var wanted = m_loopsLeft > 0 ? m_told : m_idle;
    m_loopsLeft = Math.max(0, m_loopsLeft - 1);
    if (wanted != m_over) {
      m_over = null;
    }
    if (m_running != null && m_running != wanted) {
      stop(true);
    }
    if (wanted == null || wanted == m_over) {
      return;
    }
    if (m_running == null) {
      m_running = wanted;
      m_failure = null;
      wanted.initialize();
    }
    wanted.execute();
    if (wanted.isFinished()) {
      stop(false);
      m_over = wanted;
    }
  }

  private void stop(boolean interrupted) {
    var running = m_running;
    m_running = null;
    if (running == null) {
      return;
    }
    try {
      running.end(interrupted);
    } catch (RuntimeException e) {
      fail(e, " while ending");
    }
  }

  /** The command that has the subsystems. */
  private final class Holder extends Command {
    @Override
    public InterruptionBehavior getInterruptionBehavior() {
      return InterruptionBehavior.CANCEL_INCOMING;
    }

    @Override
    public void initialize() {
      m_loopsLeft = 0;
      m_running = null;
      m_over = null;
      m_lost = false;
    }

    @Override
    public void execute() {
      try {
        run();
      } catch (RuntimeException e) {
        // It must not stop the robot's code from here: whoever told it to run decides that.
        fail(e, "");
        m_over = m_running != null ? m_running : m_told;
        stop(true);
      }
    }

    @Override
    public void end(boolean interrupted) {
      stop(true);
      m_lost = !m_lettingGo;
    }
  }
}
