package io.github.raptacon.raptaboard;

import static io.github.raptacon.raptaboard.Checks.*;
import static io.github.raptacon.raptaboard.PageTest.mistake;
import static io.github.raptacon.raptaboard.Widgets.label;
import static org.junit.jupiter.api.Assertions.assertEquals;
import static org.junit.jupiter.api.Assertions.assertFalse;
import static org.junit.jupiter.api.Assertions.assertNull;
import static org.junit.jupiter.api.Assertions.assertThrows;
import static org.junit.jupiter.api.Assertions.assertTrue;
import static org.wpilib.units.Units.Milliseconds;

import java.util.ArrayList;
import java.util.HashMap;
import java.util.List;
import java.util.Map;
import org.junit.jupiter.api.Test;
import org.junit.jupiter.api.function.Executable;
import org.junit.jupiter.params.ParameterizedTest;
import org.junit.jupiter.params.provider.ValueSource;
import org.wpilib.hardware.bus.CANPort;
import org.wpilib.networktables.PubSubOption;
import org.wpilib.networktables.StringPublisher;
import org.wpilib.simulation.AlertSim;

/** The robot's part of a run, over NetworkTables, with a made-up dashboard, sensors and time. */
// Tests written by Claude.
class ChecklistRunnerTest extends Tables {
  private final Map<String, Object> m_run = new HashMap<>();
  private StringPublisher m_sends;
  private Raptaboard m_rb;
  private boolean m_beam;
  private double m_number;

  /** Changes the run, and gives what the robot then says about its step. */
  private Map<String, Object> send(Map<String, Object> changes) {
    if (m_sends == null) {
      m_sends = m_nt.getStringTopic("/raptaboard/Checklists/Run").publishEx("json", "{}", PubSubOption.SEND_ALL);
    }
    m_run.putAll(changes);
    m_sends.set(Json.write(m_run));
    m_rb.update();
    return step();
  }

  private Map<String, Object> step() {
    return read("/raptaboard/Checklists/Step");
  }

  /** Comes to a step the robot has a part in. */
  private Map<String, Object> open(String list, String step) {
    long turn = (Long) m_run.getOrDefault("turn", 0L) + 1;
    return send(
        Map.of("id", "run-1", "path", List.of(list), "step", step, "turn", turn, "open", true, "answered", false));
  }

  private void pass(double seconds) {
    for (int i = 0; i < Math.round(seconds / 0.02); i++) {
      m_now += 0.02;
      m_rb.update();
    }
  }

  private Checklist start() {
    m_rb = new Raptaboard("main @ 4a40603", m_nt, () -> m_now);
    var hood = new Checklist("hood", "Hood");
    hood.confirm("bolts", "Bolts");
    var after = new Checklist("after", "After match");
    after.confirm("look", "Look");
    after.sublist(hood);
    after.watch("beam", "Beam", beamBreak(() -> m_beam)).ask("Broken?");
    m_rb.add(after);
    m_rb.update();
    return after;
  }

  @Test
  void aStep() {
    start();
    assertEquals("main @ 4a40603", read("/raptaboard/Checklists/Lists/after").get("code"));
    assertEquals("Hood", read("/raptaboard/Checklists/Lists/hood").get("title"));
    assertEquals(Map.of(), step());
    // A step for the operator alone: the robot has nothing to say.
    assertEquals(
        Map.of(), send(Map.of("id", "run-1", "path", List.of("after"), "step", "look", "turn", 1L, "open", false)));
    assertEquals(
        Map.of("run", "run-1", "turn", 2L, "phase", "waiting", "message", "Block the beam"), open("after", "beam"));
    m_beam = true;
    pass(0.1);
    assertEquals("asking", step().get("phase"));
    send(Map.of("answered", true));
    m_beam = false;
    pass(0.6);
    assertEquals(List.of("done", true), List.of(step().get("phase"), step().get("passed")));
    // Tried again: a new turn, and an answer to the old one is gone.
    assertEquals(
        Map.of("run", "run-1", "turn", 3L, "phase", "waiting", "message", "Block the beam"), open("after", "beam"));
    assertEquals(Map.of(), send(Map.of("open", false)));
  }

  @Test
  void theRobotComesOnInTheMiddleOfARun() {
    m_rb = raptaboard();
    m_run.put("results", List.of(Map.of("step", "look", "result", "pass")));
    open("after", "beam");
    start();
    assertEquals(List.of(Map.of("step", "look", "result", "pass")), m_rb.run().get("results"));
    assertEquals("Block the beam", step().get("message"));
  }

  @Test
  void raptaboardClosingEndsTheStep() {
    start();
    open("after", "beam");
    m_sends.close();
    m_rb.update();
    assertEquals(Map.of(), m_rb.run());
    assertEquals(Map.of(), step());
  }

  @Test
  void aStepTheCodeDoesntHave() {
    start();
    open("after", "beam");
    for (var where :
        List.<Map<String, Object>>of(
            Map.of("step", "gone"),
            Map.of("path", List.of("gone")),
            Map.of("path", List.of()),
            Map.of("path", 3),
            Map.of("step", "look"),
            Map.of("step", 3))) {
      var run = new HashMap<String, Object>(Map.of("path", List.of("after"), "step", "beam", "turn", 9L));
      run.putAll(where);
      var says = send(run);
      assertEquals(List.of("blocked", 9L), List.of(says.get("phase"), says.get("turn")), where.toString());
      assertTrue(says.get("message").toString().contains("doesn't have this step"));
    }
  }

  @ParameterizedTest
  @ValueSource(strings = {"", "hello", "[]", "{}", "3", "{\"open\": true}", "{\"open\": \"yes\", \"step\": \"beam\"}"})
  void nonsenseOpensNothing(String text) {
    start();
    open("after", "beam");
    m_sends.set(text);
    m_rb.update();
    var phase = step().get("phase");
    assertTrue(phase == null || phase.equals("blocked"), () -> "it said " + phase);
  }

  @Test
  void offeringAList() {
    var after = start();
    mistake("Add the checklist", () -> m_rb.offer(new Checklist("after", "Another")));
    try (var offered = m_nt.getStringTopic("/raptaboard/Checklists/Offer").subscribe("?")) {
      assertEquals("", offered.get());
      m_rb.offer(after);
      assertEquals("after", offered.get());
      open("after", "beam");
      assertEquals("", offered.get());
      m_rb.offer(after);
      assertEquals("", offered.get(), "not while a run is going on");
      send(Map.of("open", false, "result", "pass"));
      m_rb.offer(after);
      assertEquals("after", offered.get());
    }
  }

  @Test
  void whatACheckReadsIsShownOnItsStep() {
    m_rb = raptaboard();
    var arm = new Checklist("arm", "Arm");
    arm.watch("beam", "Beam", beamBreak(() -> m_beam));
    arm.watch("turn", "Turn", moved(() -> m_number, 0.5).unit("turns"));
    m_rb.add(arm);
    m_beam = true;
    m_number = 1.5;
    var readings = "/raptaboard/Checklists/Readings/arm/";
    try (var light = m_nt.getBooleanTopic(readings + "beam").subscribe(false)) {
      open("arm", "beam");
      // What it reads at first is clear, whichever way round it is.
      assertFalse(light.get());
      m_beam = false;
      m_rb.update();
      assertTrue(light.get());
      // Once it has passed, the light still follows the sensor.
      for (boolean isBroken : new boolean[] {false, true}) {
        m_beam = !isBroken;
        m_rb.update();
        assertEquals(true, step().get("passed"));
        assertEquals(isBroken, light.get());
      }
    }
    assertFalse(m_nt.getTopic(readings + "turn").exists(), "only the step it's at");
    open("arm", "turn");
    try (var number = m_nt.getDoubleTopic(readings + "turn").subscribe(-1)) {
      assertEquals(0, number.get(), "from where the step began, not the encoder's own zero");
      m_number = 0.25;
      m_rb.update();
      assertEquals(1.25, number.get());
      assertEquals("moved 1.25 turns", step().get("measured"));
      // Still turning: it says where it is now, for as long as the step is open.
      m_number = 0;
      m_rb.update();
      assertEquals(1.5, number.get());
    }
  }

  @Test
  void aStepsPageIsPublishedWithTheList() {
    m_rb = raptaboard();
    var page = new Page("arm", "Arm");
    page.row(label("a"));
    var list = new Checklist("arm", "Arm");
    list.confirm("turn", "Turn it").page(page);
    m_rb.add(list);
    assertEquals("Arm", read("/raptaboard/Pages/arm").get("title"));
    mistake("already another", () -> {
      var other = new Checklist("arm", "Arm");
      other.confirm("turn", "Turn it");
      m_rb.add(other);
    });
  }

  @Test
  void aTeamsOwnCheck() {
    m_rb = raptaboard();
    Check warm =
        () ->
            look ->
                m_number >= 30
                    ? Progress.pass(m_number + " °C")
                    : look.last() ? Progress.fail(m_number + " °C", "It never warmed up") : Progress.waiting("Wait");
    var list = new Checklist("warm", "Warm");
    list.watch("up", "Warm up", warm).limit(Milliseconds.of(1000));
    m_rb.add(list);
    assertEquals("Wait", open("warm", "up").get("message"));
    m_number = 31;
    pass(0.1);
    assertEquals("31.0 °C", step().get("measured"));
    m_number = 12;
    open("warm", "up");
    pass(1.1);
    assertEquals(List.of(false, "It never warmed up"), List.of(step().get("passed"), step().get("reason")));
  }

  private void failing() {
    var list = new Checklist("arm", "Arm");
    list.watch(
        "odd",
        "Odd",
        seen(
            () -> {
              throw new IllegalStateException("CAN timeout");
            }));
    m_rb.add(list);
  }

  @Test
  void aCheckThatFailsStopsTests() {
    m_rb = raptaboard();
    failing();
    var error = assertThrows(IllegalStateException.class, () -> open("arm", "odd"));
    assertTrue(error.getMessage().contains("The check of the step \"Odd\" (odd) fails"), error.getMessage());
    assertEquals("CAN timeout", error.getCause().getMessage());
  }

  @Test
  void aCheckThatFailsFailsTheStepNotTheRobot() {
    AlertSim.resetData();
    m_rb = new Raptaboard("", m_nt, () -> m_now, new RaptaboardTest.OnARobot());
    failing();
    var says = open("arm", "odd");
    assertEquals(false, says.get("passed"));
    assertEquals("The check failed: IllegalStateException: CAN timeout", says.get("reason"));
    assertEquals(
        List.of("Step \"Odd\" failed: The check failed: IllegalStateException: CAN timeout"), RaptaboardTest.alerts());
    AlertSim.resetData();
  }

  @Test
  void aWiringTestNeedsAQuestion() {
    var guard = noDropouts(() -> true);
    for (var check :
        List.of(
            canWiring(CANPort.CAN_S0),
            sensorWiring(() -> true),
            watchUntilDone(guard),
            checkWhile(watchUntilDone(guard), guard))) {
      var rb = new Raptaboard("", m_nt, () -> m_now);
      var list = new Checklist("wires", "Wires");
      var step = list.watch("step", "Step", check);
      var error = assertThrows(ChecklistException.class, () -> rb.add(list));
      assertTrue(error.getMessage().contains("needs an ask"), error.getMessage());
      step.ask("Done?");
      rb.add(list);
    }
  }

  @Test
  void partsThatCantWorkAreRefused() {
    for (Executable make :
        List.<Executable>of(
            () -> noCanErrors(),
            () -> canWiring(),
            () -> watchUntilDone(),
            () -> checkWhile(beamBreak(() -> false)),
            () -> noFlicker(() -> false, 1, 1),
            () -> noFlicker(() -> false, 6, 0),
            () -> throughRange(() -> 0, 5, 5),
            () -> throughRange(() -> 0, 85, 5))) {
      assertThrows(IllegalArgumentException.class, make);
    }
  }

  @Test
  void eachTryStartsFresh() {
    var check = sensorWiring(() -> m_beam);
    assertFalse(check.reading().m_light.getAsBoolean());
    var first = check.begin();
    first.look(new Look(0, false, false));
    m_beam = true;
    assertTrue(check.reading().m_light.getAsBoolean());
    first.look(new Look(0.02, false, false));
    m_beam = false;
    var said = first.look(new Look(0.04, false, false));
    assertEquals("The sensor changed 1×, longest 0.02 s", said.m_message);
    assertEquals("No problems so far", check.begin().look(new Look(1, false, false)).m_message);
  }

  @Test
  void theLightWhileItWaitsToBeCleared() {
    m_beam = true;
    var check = startFromCleared(beamBreak(() -> m_beam), () -> !m_beam, "Empty it");
    var light = check.reading().m_light;
    var first = check.begin();
    assertEquals("Empty it", first.look(new Look(0, false, false)).m_message);
    assertTrue(light.getAsBoolean());
    m_beam = false;
    assertEquals("Block the beam", first.look(new Look(1, false, false)).m_message);
    assertFalse(light.getAsBoolean());
    m_beam = true;
    assertTrue(light.getAsBoolean());
    // Another try, with the hand still there.
    assertEquals("Empty it", check.begin().look(new Look(2, false, false)).m_message);
    assertTrue(light.getAsBoolean());
  }

  @Test
  void waitingToBeClearedKeepsTheRestOfTheCheck() {
    assertNull(startFromCleared(seen(() -> false), () -> true).reading());
    assertEquals("Moved", startFromCleared(moved(() -> 0, 1), () -> true).reading().m_title);
    assertTrue(startFromCleared(sensorWiring(() -> true), () -> true).needsAsk());
  }

  @Test
  void wordsOfTheirOwn() {
    var top = triggered(() -> m_beam).title("Top").words("at the top", "away").trigger("Push it up");
    assertEquals("Top", top.reading().m_title);
    assertEquals("at the top", top.reading().m_on);
    var look = top.begin();
    assertEquals("Push it up", look.look(new Look(0, false, false)).m_message);
    assertEquals("It never read at the top", look.look(new Look(1, false, true)).m_reason);
  }

  @Test
  void aDropoutFromTheStartCountsAndAChangeDoesnt() {
    assertEquals("The signal dropped out 1×, longest 0 s", noDropouts(() -> false).begin().look(0));
    assertEquals("", noChange(() -> false).begin().look(0));
  }

  @Test
  void aGuardKeepsTheChecksOwnWidget() {
    var guard = noDropouts(() -> true);
    assertEquals("Beam", checkWhile(beamBreak(() -> false), guard).reading().m_title);
    assertNull(checkWhile(seen(() -> false), guard).reading());
    assertEquals("Sensor", sensorWiring(() -> true).reading().m_title);
  }

  @Test
  void aReadingThatIsntANumber() {
    m_number = Double.NaN;
    var range = throughRange(() -> m_number, 5, 85).begin();
    assertEquals(
        "Move it to 5 and 85. So far: no reading", range.look(new Look(0, false, false)).m_message);
    var rise = noIncrease("Errors", () -> m_number).begin();
    var said = new ArrayList<String>();
    for (double value : new double[] {2, Double.NaN, 2, 5}) {
      m_number = value;
      said.add(rise.look(0));
    }
    assertEquals(List.of("", "", "", "Errors: up 3"), said);
  }

  @Test
  void timesCanHaveUnits() {
    m_beam = true;
    var guard = noFlicker(() -> m_beam, 2, Milliseconds.of(500)).begin();
    m_beam = false;
    assertEquals("", guard.look(1));
    m_beam = true;
    assertEquals("The signal flickers: 2 changes in 0.5 s", guard.look(1.5));
    m_beam = false;
    var held = triggeredFor(() -> m_beam, Milliseconds.of(500)).hold("Stay").begin();
    m_beam = true;
    assertEquals("Stay", held.look(new Look(0, false, false)).m_message);
    assertEquals("triggered for 0.5 s", held.look(new Look(0.5, false, false)).m_measured);
    m_beam = false;
    assertFalse(debounced(() -> m_beam, Milliseconds.of(50)).getAsBoolean());
  }

  @Test
  void wpilibsCanStatusIsWhatItReads() {
    assertEquals(new Checks.CanCounts(0, 0, 0), Checks.canCounts(CANPort.CAN_S0));
  }
}
