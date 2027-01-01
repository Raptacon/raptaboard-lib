package io.github.raptacon.raptaboard;

import static io.github.raptacon.raptaboard.Checks.seen;
import static io.github.raptacon.raptaboard.Checks.within;
import static io.github.raptacon.raptaboard.PageTest.mistake;
import static io.github.raptacon.raptaboard.commandsv2.Motions.motion;
import static org.junit.jupiter.api.Assertions.assertEquals;
import static org.junit.jupiter.api.Assertions.assertNotEquals;
import static org.junit.jupiter.api.Assertions.assertThrows;
import static org.junit.jupiter.api.Assertions.assertTrue;

import java.util.ArrayList;
import java.util.List;
import java.util.Map;
import java.util.function.Consumer;
import org.junit.jupiter.api.BeforeEach;
import org.junit.jupiter.api.Test;
import org.junit.jupiter.params.ParameterizedTest;
import org.junit.jupiter.params.provider.CsvSource;
import org.junit.jupiter.params.provider.ValueSource;
import org.wpilib.command2.Command.InterruptionBehavior;
import org.wpilib.command2.Commands;
import org.wpilib.command2.InstantCommand;
import org.wpilib.command2.button.Trigger;
import org.wpilib.driverstation.Gamepad;
import org.wpilib.hardware.hal.RobotMode;
import org.wpilib.networktables.PubSubOption;
import org.wpilib.networktables.StringPublisher;
import org.wpilib.simulation.AlertSim;
import org.wpilib.units.Units;

/** Checklist steps that run motors: what the operator is told, and what is kept off the motors. */
// Tests written by Claude.
class RunStepTest extends MotorTables {
  private static final String STEP = "/raptaboard/Checklists/Step";
  private static final String HOLD = "Hold A on controller 0 to start";
  private static final String KEEP = "Keep holding A on controller 0";
  private static final String CLEAR = "Check that everyone is clear of the robot";
  private static final String ENABLE = "Click Enable in the Driver Station";
  private static final String UTILITY = "Pick Utility mode in the Driver Station";

  private Mechanism m_flywheel;
  private Mechanism m_drive;
  private StringPublisher m_run;
  private int m_turn;
  private double m_rpm;

  @BeforeEach
  void makeRobot() {
    m_flywheel = new Mechanism("Flywheel");
    m_drive = new Mechanism("Drive");
    m_rb = raptaboard();
    m_run = m_nt.getStringTopic("/raptaboard/Checklists/Run").publishEx("json", "{}", PubSubOption.SEND_ALL);
  }

  private static ControllerButton b() {
    return ControllerButton.of(0, Gamepad.Button.FACE_RIGHT);
  }

  /** The usual step, with a second to stay at its speed. */
  private Step.Run spin(double limit, Consumer<Step.Run> options) {
    var list = new Checklist("flywheel", "Flywheel");
    var step =
        list.run("spin", "Spin to 2000 rpm", motion(m_flywheel.go("test")), a(), limit)
            .check(within(() -> m_rpm, 2000, 50).forTime(1).unit("rpm"));
    options.accept(step);
    list.confirm("look", "Nothing loose");
    m_rb.add(list);
    return step;
  }

  /** Comes to a step, or tries it again. */
  private void open(String list, String step) {
    m_turn++;
    send(list, step, true);
  }

  private void close() {
    send("flywheel", "spin", false);
  }

  private void send(String list, String step, boolean open) {
    m_run.set(
        Json.write(
            Map.of("id", "run-1", "turn", m_turn, "path", List.of(list), "step", step, "open", open)));
    loops(2);
  }

  private void begin(double limit, Consumer<Step.Run> options) {
    spin(limit, options);
    begin("flywheel", "spin");
  }

  private void begin(String list, String step) {
    mode(RobotMode.UTILITY, false, false);
    open(list, step);
    mode(RobotMode.UTILITY);
  }

  private void at(String phase, String message) {
    assertEquals(List.of(phase, message), says(STEP));
  }

  private void found(boolean passed, String what) {
    var says = read(STEP);
    assertEquals("done", says.get("phase"));
    assertEquals(passed, says.get("passed"));
    assertEquals(what, says.get(passed ? "measured" : "reason"));
  }

  private void motor(String does) {
    assertEquals(does, m_flywheel.m_output);
  }

  @Test
  void whatTheDashboardGets() {
    spin(5, step -> step.ask("Did it settle?"));
    var step = firstOf(read("/raptaboard/Checklists/Lists/flywheel").get("steps"));
    assertEquals("run", step.get("kind"));
    assertEquals("hold", step.get("control"));
    assertEquals(5.0, ((Number) step.get("limit_s")).doubleValue());
    assertEquals(
        plain(Map.of("port", 0, "button", "face_down", "label", "A")), plain(step.get("controller")));
    assertEquals("both", step.get("verdict"));
    assertEquals(true, step.get("acknowledge"));
  }

  @Test
  void fromHoldingToTheAnswer() {
    begin(5, step -> step.ask("Did the graph settle?"));
    at("ready", HOLD);
    motor("stopped"); // Its default command is off: the step has it.
    hold(true);
    at("running", KEEP + ". Waiting for 2000 rpm");
    motor("test");
    m_rpm = 2010;
    waitFor(1.2);
    // The robot is content, and it runs on for the operator to look.
    at(
        "running",
        "The robot saw 2010 rpm for 1.0 s. " + KEEP + " and look:\nDid the graph settle?\nLet go to answer");
    waitFor(2);
    motor("test");
    hold(false);
    found(true, "2010 rpm for 1.0 s");
    motor("stopped"); // Its default command stays off until the step is closed.
    close();
    assertEquals(Map.of(), read(STEP));
    loop();
    motor("default");
  }

  @ParameterizedTest
  @ValueSource(strings = {"time", "disable"})
  void otherWaysToStopLookingAskToo(String end) {
    begin(3, step -> step.ask("Did the graph settle?"));
    m_rpm = 2000;
    hold(true);
    waitFor(1.2);
    assertEquals("running", says(STEP).getFirst());
    if (end.equals("time")) {
      waitFor(2);
    } else {
      mode(RobotMode.UTILITY, false, false);
    }
    found(true, "2000 rpm for 1.0 s");
    motor("stopped");
  }

  @Test
  void theRobotsNoStopsItAndNobodyIsAsked() {
    begin(2, step -> step.ask("Did the graph settle?"));
    hold(true);
    waitFor(2.1);
    found(false, "It has to stay within 50 of 2000");
    motor("stopped");
  }

  @Test
  void lettingGoStopsItInTwoLoopsAndTheCheckStartsOver() {
    begin(5, step -> {});
    m_rpm = 2000;
    hold(true);
    waitFor(0.8);
    hold(false);
    motor("stopped");
    at("ready", "Stopped before it was done. " + HOLD);
    hold(true);
    waitFor(0.8);
    assertEquals("running", says(STEP).getFirst());
    waitFor(0.4);
    found(true, "2000 rpm for 1.0 s");
    waitFor(1);
    motor("stopped"); // Still held, and done all the same.
  }

  @Test
  void theNextTryNeedsANewPress() {
    begin(2, step -> {});
    hold(true);
    waitFor(2.1);
    assertEquals(false, read(STEP).get("passed"));
    open("flywheel", "spin");
    at("blocked", "Let go of A on controller 0 first");
    motor("stopped");
    hold(false);
    hold(true);
    motor("test");
  }

  @Test
  void theOperatorAloneDecides() {
    begin(5, step -> step.check(null).ask("Did it turn the right way?"));
    hold(true);
    waitFor(1);
    at("running", KEEP + " and look:\nDid it turn the right way?\nLet go to answer");
    hold(false);
    assertEquals(true, read(STEP).get("passed"));
    assertTrue(((String) read(STEP).get("measured")).startsWith("ran for 1.0"));
  }

  @Test
  void theOperatorAloneStillHasATimeLimit() {
    begin(1, step -> step.check(null).ask("Did it turn the right way?"));
    hold(true);
    waitFor(1.2);
    found(true, "ran for 1 s");
    motor("stopped");
  }

  @Test
  void aCheckWithNoLastWordStillHasATimeLimit() {
    begin(1, step -> step.check(() -> look -> Progress.waiting("Listening")));
    hold(true);
    at("running", KEEP + ". Listening");
    waitFor(1.2);
    found(false, "Took longer than 1 s");
    motor("stopped");
  }

  @Test
  void aToggle() {
    begin(5, step -> step.toggle().ask("Did the graph settle?"));
    at("ready", "Press A on controller 0 to start");
    hold(true);
    hold(false);
    waitFor(0.5);
    at("running", "Press A on controller 0 to stop. Waiting for 2000 rpm");
    motor("test");
    m_rpm = 2000;
    waitFor(1.2);
    at(
        "running",
        "The robot saw 2000 rpm for 1.0 s. Leave it running and look:\nDid the graph settle?\n"
            + "Press A on controller 0 to stop it and answer");
    hold(true);
    found(true, "2000 rpm for 1.0 s");
    motor("stopped");
  }

  @Test
  void theNextMotorStepNeedsANewPress() {
    var second = new Mechanism("Second");
    var list = new Checklist("two", "Two");
    list.run("one", "One", motion(m_flywheel.go("test one")), a(), 5).check(seen(() -> m_rpm > 0));
    list.run("two", "Two", motion(second.go("test two")), a(), Units.Seconds.of(5)).check(seen(() -> m_rpm > 0));
    m_rb.add(list);
    begin("two", "one");
    hold(true);
    m_rpm = 1;
    waitFor(1);
    assertEquals(true, read(STEP).get("passed"));
    open("two", "two");
    loop();
    at("blocked", "Let go of A on controller 0 first");
    motor("default");
    assertEquals("stopped", second.m_output);
  }

  @ParameterizedTest
  @CsvSource({"UTILITY, false, false", "TELEOPERATED, true, false", "UTILITY, true, true"})
  void whenItMayNotRun(RobotMode mode, boolean enabled, boolean fms) {
    begin(5, step -> {});
    hold(true);
    motor("test");
    mode(mode, enabled, fms);
    at(
        "blocked",
        fms
            ? "Motors can't be tested on the field: the FMS is connected"
            : enabled
                ? "1. " + UTILITY + "\n2. " + CLEAR + "\n3. " + ENABLE
                : "1. " + CLEAR + "\n2. " + ENABLE);
    assertNotEquals("test", m_flywheel.m_output);
    mode(RobotMode.UTILITY);
    // Held all along, and it still doesn't start again by itself.
    at("blocked", "Let go of A on controller 0 first");
    motor("stopped");
  }

  @Test
  void aStepWaitingForItsAnswerGivesTheRobotBack() {
    begin(5, step -> {});
    m_rpm = 2000;
    hold(true);
    waitFor(1.2);
    found(true, "2000 rpm for 1.0 s");
    motor("stopped");
    mode(RobotMode.TELEOPERATED);
    loop();
    motor("default");
    found(true, "2000 rpm for 1.0 s");
  }

  @Test
  void aMissingControllerIsSaidBeforeEnabling() {
    spin(5, step -> {});
    plugIn(false);
    mode(RobotMode.UTILITY, false, false);
    open("flywheel", "spin");
    at("blocked", "1. Plug in controller 0\n2. " + CLEAR + "\n3. " + ENABLE);
    mode(RobotMode.TELEOPERATED, false, false);
    at("blocked", "1. Plug in controller 0\n2. " + UTILITY + "\n3. " + CLEAR + "\n4. " + ENABLE);
    mode(RobotMode.UTILITY);
    at("blocked", "Plug in controller 0");
  }

  @Test
  void aNormalButtonForTheSameSubsystemDoesNothing() {
    new Trigger(() -> new Gamepad(0).getFaceRightButton()).whileTrue(m_flywheel.go("normal"));
    begin(5, step -> {});
    press("right", true);
    loops(2);
    motor("stopped");
    hold(true);
    motor("test");
    hold(false);
    close();
    press("right", false);
    loops(2);
    press("right", true);
    loops(2);
    motor("normal");
  }

  @Test
  void itCanOwnMoreSubsystems() {
    var list = new Checklist("more", "More");
    list.run("go", "Go", motion(m_flywheel.go("test"), m_drive), a(), 5).ask("Well?");
    m_rb.add(list);
    begin("more", "go");
    assertEquals("stopped", m_drive.m_output);
  }

  @Test
  void anIdleCommandCanHoldAnotherSubsystem() {
    begin(5, step -> step.idle(motion(m_drive.go("hold position"))));
    assertEquals("hold position", m_drive.m_output);
    hold(true);
    assertEquals("stopped", m_drive.m_output);
    hold(false);
    assertEquals("hold position", m_drive.m_output);
  }

  @Test
  void cancelAllStopsItUntilTheButtonIsLetGo() {
    begin(5, step -> {});
    hold(true);
    m_scheduler.cancelAll();
    loops(3);
    at("blocked", "Something else stopped it. Let go of A on controller 0 first");
    motor("stopped");
    hold(false);
    at("ready", "Something else stopped it. " + HOLD);
    hold(true);
    motor("test");
  }

  @Test
  void aCommandThatWontGiveWay() {
    spin(5, step -> {});
    mode(RobotMode.UTILITY);
    m_scheduler.schedule(
        m_flywheel.go("climb").withInterruptBehavior(InterruptionBehavior.CANCEL_INCOMING).withName("Climb"));
    open("flywheel", "spin");
    at("blocked", "Climb is using the Flywheel: stop it first");
    motor("climb");
  }

  @Test
  void anotherCommandThatStartsIsPointedOut() {
    new Trigger(() -> new Gamepad(0).getFaceDownButton()).whileTrue(m_drive.go("Snap to 0"));
    begin(5, step -> {});
    hold(true);
    waitFor(0.1);
    at("running", KEEP + ". Waiting for 2000 rpm\nAlso started: Snap to 0");
    hold(false);
    // Still there to read once the hand is free. The drivetrain's default command, which is back, isn't.
    at("ready", "Stopped before it was done. " + HOLD + "\nAlso started: Snap to 0");
  }

  @Test
  void aCommandThatEndsByItselfIsntRepeated() {
    var starts = new ArrayList<Integer>();
    var list = new Checklist("once", "Once");
    list.run("go", "Go", motion(new InstantCommand(() -> starts.add(1), m_flywheel)), a(), 5).ask("Well?");
    m_rb.add(list);
    begin("once", "go");
    hold(true);
    waitFor(1);
    assertEquals(List.of(1), starts);
  }

  @Test
  void mistakes() {
    var list = new Checklist("bad", "Bad");
    list.run("a", "A", motion(m_flywheel.go("x")), a(), 5);
    mistake("Bad, step \"a\" needs a check, or an ask", () -> m_rb.add(list));
    var both = new Checklist("both", "Both");
    both.run("a", "A", motion(m_flywheel.go("x")), a(), 5).ask("Well?").verdict(Verdict.BOTH);
    mistake("needs a check, or an ask", () -> m_rb.add(both));
    var limit = new Checklist("limit", "Limit");
    limit.run("a", "A", motion(m_flywheel.go("x")), a(), 0).ask("Well?");
    mistake("the limit is more than 0 and at most 600 s, not 0", () -> m_rb.add(limit));
    mistake("has no subsystem", () -> motion(Commands.none()));
    mistake("numbered 0 to 5", () -> ControllerButton.of(6, Gamepad.Button.FACE_DOWN));
    mistake("can't show the button GUIDE", () -> ControllerButton.of(0, Gamepad.Button.GUIDE));

    var command = m_flywheel.go("x");
    var twice = new Checklist("twice", "Twice");
    twice.run("a", "A", motion(command), a(), 5).ask("Well?");
    twice.run("b", "B", motion(command), b(), 5).ask("Well?");
    mistake("Twice, step \"b\": its command (or idle) can't be used here. Make a new one", () -> m_rb.add(twice));

    var step = spin(5, each -> {});
    mistake("set its idle before adding", () -> step.idle(motion(m_drive.go("y"))));
  }

  @Test
  void aListCanBeAddedAgain() {
    var list = new Checklist("again", "Again");
    var step = list.run("go", "Go", motion(m_flywheel.go("test")), a(), 5).ask("Well?");
    m_rb.add(list);
    step.text("Stand back.");
    m_rb.add(list);
    begin("again", "go");
    hold(true);
    motor("test");
  }

  private Checklist failing(List<Boolean> ends) {
    var list = new Checklist("bad", "Bad");
    list.run("go", "Go", motion(bad(m_flywheel, ends)), a(), 5).ask("Did it move?");
    return list;
  }

  @Test
  void aCommandThatFailsStopsTests() {
    m_rb.add(failing(new ArrayList<>()));
    begin("bad", "go");
    var error = assertThrows(IllegalStateException.class, () -> hold(true));
    assertEquals("no such motor", error.getMessage());
    motor("stopped");
  }

  @Test
  void onARobotTheStepFailsAndTheMotorsStop() {
    AlertSim.resetData();
    m_rb = new Raptaboard("", m_nt, () -> m_now, new RaptaboardTest.OnARobot());
    var ends = new ArrayList<Boolean>();
    m_rb.add(failing(ends));
    begin("bad", "go");
    hold(true);
    waitFor(0.5);
    motor("stopped");
    assertEquals(List.of(true), ends, "stopped once, and not started again");
    found(false, "The command failed: IllegalStateException: no such motor");
    assertEquals(
        List.of("Step \"Go\" failed: The command failed: IllegalStateException: no such motor"),
        RaptaboardTest.alerts());
    hold(false);
    close();
    waitFor(0.1);
    motor("default"); // Given back.
  }

  @Test
  void onARobotOneThatFailsWhileEnding() {
    m_rb = new Raptaboard("", m_nt, () -> m_now, new RaptaboardTest.OnARobot());
    var list = new Checklist("bad", "Bad");
    var command =
        m_flywheel
            .go("bad")
            .finallyDo(
                () -> {
                  throw new IllegalStateException("no such motor");
                });
    list.run("go", "Go", motion(command), a(), 5).ask("Did it move?");
    m_rb.add(list);
    begin("bad", "go");
    hold(true);
    motor("bad");
    hold(false);
    waitFor(0.1);
    motor("stopped");
    assertEquals(true, read(STEP).get("passed"));
  }

  @Test
  void onARobotAPartThatStopsGivesTheMotorsBack() {
    var broken = new boolean[1];
    m_rb =
        new Raptaboard(
            "",
            m_nt,
            () -> {
              if (broken[0]) {
                throw new IllegalStateException("no clock");
              }
              return m_now;
            },
            new RaptaboardTest.OnARobot());
    begin(5, step -> {});
    hold(true);
    motor("test");
    broken[0] = true;
    loops(3);
    motor("default");
  }
}
