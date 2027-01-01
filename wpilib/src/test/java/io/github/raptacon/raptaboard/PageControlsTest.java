package io.github.raptacon.raptaboard;

import static io.github.raptacon.raptaboard.Checks.seen;
import static io.github.raptacon.raptaboard.PageTest.mistake;
import static io.github.raptacon.raptaboard.Widgets.label;
import static io.github.raptacon.raptaboard.commandsv2.Motions.motion;
import static org.junit.jupiter.api.Assertions.assertEquals;
import static org.junit.jupiter.api.Assertions.assertThrows;
import static org.junit.jupiter.api.Assertions.assertTrue;

import java.util.ArrayList;
import java.util.List;
import java.util.Map;
import org.junit.jupiter.api.BeforeEach;
import org.junit.jupiter.api.Test;
import org.junit.jupiter.params.ParameterizedTest;
import org.junit.jupiter.params.provider.CsvSource;
import org.junit.jupiter.params.provider.ValueSource;
import org.wpilib.command2.button.CommandGamepad;
import org.wpilib.command2.button.Trigger;
import org.wpilib.driverstation.Gamepad;
import org.wpilib.hardware.hal.RobotMode;
import org.wpilib.networktables.PubSubOption;
import org.wpilib.networktables.StringPublisher;
import org.wpilib.simulation.AlertSim;
import org.wpilib.units.Units;

/** A page's controls: what the operator is told, and what is kept off the motors. */
// Tests written by Claude.
class PageControlsTest extends MotorTables {
  private static final String STATE = "/raptaboard/PageControls";
  private static final String READY = "Ready: the buttons work now";
  private static final String LET_GO = "Let go of A on controller 0 first";
  private static final String CLEAR = "Check that everyone is clear of the robot";
  private static final String ENABLE = "Click Enable in the Driver Station";

  private Mechanism m_arm;
  private Mechanism m_drive;
  private Page m_page;
  private StringPublisher m_shown;

  @BeforeEach
  void makeRobot() {
    m_arm = new Mechanism("Arm");
    m_drive = new Mechanism("Drive");
    m_rb = raptaboard();
    m_shown = m_nt.getStringTopic("/raptaboard/OpenPage").publish();
  }

  private static ControllerButton b() {
    return ControllerButton.of(0, Gamepad.Button.FACE_RIGHT);
  }

  private static Page page(String id) {
    var page = new Page(id, "Arm");
    page.row(label("The arm"));
    return page;
  }

  /** A page that moves the arm up (A, held) and down (B, a toggle). */
  private Page arm() {
    m_page = page("arm");
    m_page.control("Up", motion(m_arm.go("up")), a(), 2);
    m_page.control("Down", motion(m_arm.go("down")), b(), Units.Seconds.of(5)).toggle();
    return m_page;
  }

  /** Adds the page, enables the robot and opens it. */
  private void start(Page page) {
    m_rb.add(page);
    mode(RobotMode.UTILITY);
    open(page.m_id);
    assertEquals(List.of("ready", READY), says(STATE));
  }

  private void open(String id) {
    m_shown.set(id);
    loops(2);
  }

  private void pressB(boolean down) {
    press("right", down);
    loops(2);
  }

  private void expect(String motor, String phase, String message) {
    assertEquals(motor, m_arm.m_output);
    assertEquals(List.of(phase, message), says(STATE));
  }

  private void motor(String does) {
    assertEquals(does, m_arm.m_output);
  }

  @Test
  void whatTheDashboardGets() {
    var controls = (List<?>) arm().toMap().get("controls");
    assertEquals(
        plain(
            Map.of(
                "title", "Up",
                "control", "hold",
                "controller", Map.of("port", 0, "button", "face_down", "label", "A"),
                "limit_s", 2.0)),
        plain(controls.getFirst()));
    assertEquals("toggle", ((Map<?, ?>) controls.getLast()).get("control"));
  }

  @Test
  void itRunsWhileHeld() {
    start(arm());
    motor("stopped"); // Its default command is off.
    hold(true);
    expect("up", "running", "Up. Let go of A on controller 0 to stop");
    assertEquals(0, ((Number) read(STATE).get("running")).intValue());
    hold(false);
    expect("stopped", "ready", READY);
  }

  @Test
  void aToggle() {
    start(arm());
    pressB(true);
    pressB(false);
    waitFor(1);
    expect("down", "running", "Down. Press B on controller 0 to stop");
    pressB(true);
    motor("stopped");
  }

  @Test
  void oneAtATime() {
    start(arm());
    hold(true);
    pressB(true);
    motor("up");
    hold(false);
    waitFor(0.2);
    // B was pressed while Up ran: it needs a new press.
    expect("stopped", "blocked", "Let go of B on controller 0 first");
    pressB(false);
    pressB(true);
    motor("down");
  }

  @Test
  void theTimeLimit() {
    start(arm());
    hold(true);
    waitFor(1.8);
    motor("up");
    waitFor(0.3);
    expect("stopped", "blocked", "Stopped after 2 s. " + LET_GO);
    hold(false);
    expect("stopped", "ready", "Stopped after 2 s");
    hold(true);
    motor("up");
  }

  @Test
  void aCommandThatEndsByItself() {
    var page = page("once");
    page.control("Up", motion(m_arm.goFor("up", 5)), a(), 2);
    start(page);
    hold(true);
    loop(); // A command with two parts takes a loop more.
    motor("up");
    loops(10);
    expect("stopped", "blocked", "Up: done. " + LET_GO);
    hold(false);
    hold(true);
    loop();
    motor("up");
  }

  @Test
  void onlyTheOpenPage() {
    start(arm());
    hold(true);
    open("");
    motor("stopped");
    loop();
    motor("default"); // Given back.
    assertEquals(Map.of(), read(STATE));
    open("arm");
    motor("stopped"); // Still held from before: a new press.
    hold(false);
    hold(true);
    motor("up");
  }

  @Test
  void aPageTakenBack() {
    start(arm());
    hold(true);
    m_rb.remove(m_page);
    loops(3);
    motor("default");
    m_page.control("More", motion(m_arm.go("more")), ControllerButton.of(0, Gamepad.Button.FACE_UP), 1);
    m_rb.add(m_page);
    loops(2);
    motor("stopped");
    hold(false);
    hold(true);
    motor("up");
  }

  @ParameterizedTest
  @CsvSource({"UTILITY, false, false", "TELEOPERATED, true, false", "UTILITY, true, true"})
  void theWrongModeStopsIt(RobotMode mode, boolean enabled, boolean fms) {
    start(arm());
    hold(true);
    motor("up");
    mode(mode, enabled, fms);
    assertEquals(
        List.of(
            "blocked",
            fms
                ? "Motors can't be tested on the field: the FMS is connected"
                : enabled
                    ? "1. Pick Utility mode in the Driver Station\n2. " + CLEAR + "\n3. " + ENABLE
                    : "1. " + CLEAR + "\n2. " + ENABLE),
        says(STATE));
    mode(RobotMode.UTILITY);
    expect("stopped", "blocked", LET_GO);
  }

  @Test
  void anUnpluggedControllerStopsIt() {
    start(arm());
    hold(true);
    plugIn(false);
    loops(2);
    expect("stopped", "blocked", "Its controller was unplugged. Plug in controller 0");
    press("down", true);
    plugIn(true);
    loops(5);
    expect("stopped", "blocked", "Its controller was unplugged. " + LET_GO);
  }

  @Test
  void twoControllers() {
    var page = page("two");
    page.control("Up", motion(m_arm.go("up")), a(), 2);
    page.control("Down", motion(m_arm.go("down")), ControllerButton.of(1, Gamepad.Button.FACE_DOWN), 2);
    m_rb.add(page);
    mode(RobotMode.UTILITY);
    open("two");
    assertEquals(List.of("ready", READY + ". Plug in controller 1 for the rest"), says(STATE));
    plugIn(false);
    loops(2);
    assertEquals(List.of("blocked", "Plug in controller 0 and controller 1"), says(STATE));
  }

  @Test
  void cancelAllStopsIt() {
    start(arm());
    hold(true);
    m_scheduler.cancelAll();
    loops(3);
    expect("stopped", "blocked", "Something else stopped it. " + LET_GO);
  }

  @Test
  void normalButtonsAndSticksDoNothing() {
    var page = page("more");
    page.control("Up", motion(m_arm.go("up"), m_drive), a(), 2);
    new Trigger(() -> new Gamepad(0).getFaceDownButton()).whileTrue(m_arm.go("normal"));
    start(page);
    m_scheduler.schedule(m_drive.go("sticks"));
    loops(2);
    assertEquals("stopped", m_drive.m_output);
    hold(true);
    motor("up");
  }

  @Test
  void anotherCommandThatStartsIsPointedOut() {
    new Trigger(() -> new Gamepad(0).getFaceDownButton()).whileTrue(m_drive.go("normal"));
    start(arm());
    hold(true);
    loops(2);
    expect("up", "running", "Up. Let go of A on controller 0 to stop. Also started: normal");
  }

  @Test
  void withTheRobotsCommandsTurnedOff() {
    m_rb.add(arm());
    m_scheduler.disable();
    mode(RobotMode.UTILITY);
    open("arm");
    hold(true);
    assertEquals(List.of("blocked", "The robot's commands are turned off"), says(STATE));
    motor("nothing");
  }

  @Test
  void aChecklistsStepComesFirst() {
    start(arm());
    var list = new Checklist("arm", "Arm");
    list.run("up", "Arm up", motion(m_arm.go("step")), a(), 5).check(seen(() -> false));
    m_rb.add(list);
    try (var run =
        m_nt.getStringTopic("/raptaboard/Checklists/Run").publishEx("json", "{}", PubSubOption.SEND_ALL)) {
      run.set(Json.write(Map.of("id", "1", "turn", 1, "path", List.of("arm"), "step", "up", "open", true)));
      loops(2);
      assertEquals(List.of("blocked", "The checklist's step has the motors now"), says(STATE));
      hold(true);
      motor("step");
      run.set("{}");
      loops(6);
      motor("stopped"); // The page has it back, and A is still down.
      hold(false);
      hold(true);
      motor("up");
    }
  }

  @Test
  void hintsCountAfterTheControls() {
    m_rb.add(arm());
    m_page.hint("Lights", Gamepad.Button.FACE_UP, 0);
    start(m_page);
    press("up", true);
    loops(2);
    var state = read(STATE);
    assertEquals("ready", state.get("phase"));
    assertEquals(plain(List.of(2)), plain(state.get("pressed")));
    assertEquals(3, ((List<?>) m_page.toMap().get("controls")).size());
  }

  @Test
  void aControllerWithAName() {
    var page = page("named");
    page.control("Up", motion(m_arm.go("up")), a().name("driver").label("Cross"), 2);
    assertEquals("driver", ((Map<?, ?>) firstOf(page.toMap().get("controls")).get("controller")).get("name"));
    start(page);
    hold(true);
    expect("up", "running", "Up. Let go of Cross on the driver controller to stop");
    plugIn(false);
    loops(2);
    expect("stopped", "blocked", "Its controller was unplugged. Plug in the driver controller (0)");
  }

  @Test
  void aButtonFromTheRobotsOwnController() {
    var button = Gamepad.Button.FACE_UP;
    assertEquals("Y on controller 3", ControllerButton.of(new Gamepad(3), button).toString());
    assertEquals(
        "Y on controller 3", ControllerButton.of(new CommandGamepad(3).getHID().getHID(), button).toString());
  }

  @Test
  void aCommandThatFailsStopsTests() {
    var page = page("bad");
    page.control("Up", motion(bad(m_arm, new ArrayList<>())), a(), 2);
    start(page);
    assertThrows(IllegalStateException.class, () -> hold(true));
    motor("stopped");
  }

  @Test
  void aCommandThatFailsOnARobot() {
    AlertSim.resetData();
    m_rb = new Raptaboard("", m_nt, () -> m_now, new RaptaboardTest.OnARobot());
    var ends = new ArrayList<Boolean>();
    var page = page("bad");
    page.control("Up", motion(bad(m_arm, ends)), a(), 2);
    start(page);
    hold(true);
    loops(5);
    assertEquals(List.of(true), ends, "stopped once, and not started again while the button is down");
    var failed = "its command failed: IllegalStateException: no such motor";
    expect("stopped", "blocked", "Up: " + failed + ". " + LET_GO);
    assertEquals(List.of("Arm, \"Up\" stopped: " + failed), RaptaboardTest.alerts());
  }

  @Test
  void mistakes() {
    var page = page("bad");
    mistake("has no subsystem", () -> motion(org.wpilib.command2.Commands.none()));
    for (double limit : new double[] {0, 601, Double.NaN}) {
      mistake("at most 600 s", () -> page.control("X", motion(m_arm.go("x")), a(), limit));
    }
    mistake("needs a title", () -> page.control(" ", motion(m_arm.go("x")), a(), 5));
    var command = m_arm.go("x");
    page.control("X", motion(command), a(), 5);
    mistake(
        "A on controller 0 is already for \"X\"", () -> page.control("Y", motion(m_arm.go("y")), a(), 5));
    mistake("Make a new one for the page", () -> page.control("Y", motion(command), b(), 5));
    mistake("come from one command framework", () -> page.control("Y", name -> null, b(), 5));
    page.idle(motion(m_arm.go("idle")));
    mistake("it has one already", () -> page.idle(motion(m_arm.go("idle"))));
  }

  @ParameterizedTest
  @ValueSource(strings = {"control", "toggle", "idle"})
  void afterAddingItsTooLate(String what) {
    var page = page("late");
    var control = page.control("X", motion(m_arm.go("x")), a(), 5);
    m_rb.add(page);
    mistake(
        "before adding it",
        () -> {
          switch (what) {
            case "control" -> page.control("Y", motion(m_arm.go("y")), b(), 5);
            case "toggle" -> control.toggle();
            default -> page.idle(motion(m_arm.go("y")));
          }
        });
    assertTrue(page.m_controls.size() == 1);
  }
}
