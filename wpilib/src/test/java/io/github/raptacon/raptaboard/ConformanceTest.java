package io.github.raptacon.raptaboard;

import static io.github.raptacon.raptaboard.Widgets.label;
import static io.github.raptacon.raptaboard.commandsv2.Motions.motion;
import static org.junit.jupiter.api.Assertions.assertEquals;
import static org.junit.jupiter.api.Assertions.assertTrue;

import java.util.ArrayList;
import java.util.HashMap;
import java.util.List;
import java.util.Map;
import java.util.Set;
import java.util.function.BooleanSupplier;
import java.util.stream.Stream;
import org.junit.jupiter.api.AfterEach;
import org.junit.jupiter.api.BeforeEach;
import org.junit.jupiter.params.ParameterizedTest;
import org.junit.jupiter.params.provider.Arguments;
import org.junit.jupiter.params.provider.MethodSource;
import org.wpilib.command2.Command;
import org.wpilib.command2.button.Trigger;
import org.wpilib.driverstation.Gamepad;
import org.wpilib.hardware.bus.CANPort;
import org.wpilib.hardware.hal.RobotMode;
import org.wpilib.math.util.MathShared;
import org.wpilib.math.util.MathSharedStore;
import org.wpilib.networktables.PubSubOption;
import org.wpilib.networktables.StringPublisher;
import org.wpilib.simulation.DriverStationSim;

/**
 * Plays the shared tests in {@code conformance/}, which say what the library does in every language. Its README
 * explains them. A case with both a step and a page runs twice.
 */
// Tests written by Claude.
class ConformanceTest extends MotorTables {
  private static final double SETTLED = 0.1;
  private static final double LAST = 0.5;
  private static final Set<String> ABOUT =
      Set.of("command", "check", "sticky", "ask", "limit", "toggle", "idle", "filter", "guards", "cleared");

  private final Map<String, Object> m_inputs =
      new HashMap<>(
          Map.ofEntries(
              Map.entry("mode", "utility"),
              Map.entry("enabled", false),
              Map.entry("fms", false),
              Map.entry("button", false),
              Map.entry("plugged_in", true),
              Map.entry("sensor", 0L),
              Map.entry("can", List.of(0L, 0L, 0L)),
              Map.entry("open", true),
              Map.entry("dashboard", true),
              Map.entry("answered", false),
              Map.entry("own_button", false),
              Map.entry("taken", false),
              Map.entry("updates", true)));
  private Mechanism m_mechanism;
  private boolean m_onPage;
  private StringPublisher m_topic;
  private int m_turn;
  private final MathShared m_wpilib = MathSharedStore.getMathShared();

  static Stream<Arguments> cases() {
    return Stream.of("motors", "checks").flatMap(ConformanceTest::cases);
  }

  private static Stream<Arguments> cases(String file) {
    var cases = (List<?>) Json.readObject("{\"cases\": " + file(file + ".json") + "}").get("cases");
    return cases.stream()
        .map(each -> (Map<?, ?>) each)
        .flatMap(
            each ->
                Stream.of("step", "page")
                    .filter(each::containsKey)
                    .map(kind -> Arguments.of(file + ": " + each.get("name"), kind, each)));
  }

  private double number() {
    return ((Number) m_inputs.get("sensor")).doubleValue();
  }

  private boolean isOn() {
    return m_inputs.get("sensor") instanceof Number number
        ? number.doubleValue() != 0
        : Boolean.TRUE.equals(m_inputs.get("sensor"));
  }

  private Checks.CanCounts canCounts(CANPort bus) {
    var counts = numbers(m_inputs.get("can"));
    return new Checks.CanCounts((int) counts[0], (int) counts[1], (int) counts[2]);
  }

  /** WPILib's filters go by its clock, which a robot has in common with this library. */
  @BeforeEach
  void sameClock() {
    MathSharedStore.setMathShared(
        new MathShared() {
          @Override
          public void reportError(String error, StackTraceElement[] stackTrace) {
            m_wpilib.reportError(error, stackTrace);
          }

          @Override
          public double getTimestamp() {
            return m_now;
          }
        });
  }

  @AfterEach
  void asItWas() {
    MathSharedStore.setMathShared(m_wpilib);
    Checks.s_canCounts = Checks::canCounts;
  }

  private static double[] numbers(Object list) {
    return ((List<?>) list).stream().mapToDouble(each -> ((Number) each).doubleValue()).toArray();
  }

  private BooleanSupplier filtered(Map<?, ?> about) {
    if (!(about.get("filter") instanceof Map<?, ?> filters)) {
      return this::isOn;
    }
    var filter = filters.entrySet().iterator().next();
    double seconds = numbers(filter.getValue())[0];
    return switch ((String) filter.getKey()) {
      case "debounced" -> Checks.debounced(this::isOn, seconds);
      default -> throw new IllegalArgumentException("this runner doesn't know " + filter.getKey());
    };
  }

  private Guard[] guards(Map<?, ?> about) {
    var guards = new ArrayList<Guard>();
    if (about.get("guards") instanceof Map<?, ?> all) {
      for (var guard : all.entrySet()) {
        var given = numbers(guard.getValue());
        guards.add(
            switch ((String) guard.getKey()) {
              case "no_flicker" -> Checks.noFlicker(this::isOn, (int) given[0], given[1]);
              case "no_increase" -> Checks.noIncrease("Errors", this::number);
              case "no_can_errors" -> Checks.noCanErrors(CANPort.CAN_S0);
              default -> throw new IllegalArgumentException("this runner doesn't know " + guard.getKey());
            });
      }
    }
    return guards.toArray(Guard[]::new);
  }

  private Check check(Map<?, ?> about) {
    Checks.s_canCounts = this::canCounts;
    var guards = guards(about);
    if (((Map<?, ?>) about.get("check")).containsKey("watch_until_done")) {
      return Checks.watchUntilDone(guards);
    }
    var check = checkAlone(about);
    if (about.get("cleared") instanceof Boolean cleared) {
      check = Checks.startFromCleared(check, () -> isOn() == cleared);
    }
    return guards.length == 0 ? check : Checks.checkWhile(check, guards);
  }

  private Check checkAlone(Map<?, ?> about) {
    var check = ((Map<?, ?>) about.get("check")).entrySet().iterator().next();
    var given = numbers(check.getValue());
    var sensor = filtered(about);
    boolean sticky = Boolean.TRUE.equals(about.get("sticky"));
    return switch ((String) check.getKey()) {
      case "within" -> Checks.within(this::number, given[0], given[1]).unit("rpm");
      case "moved" -> Checks.moved(this::number, given[0]).unit("turns");
      case "through_range" -> Checks.throughRange(this::number, given[0], given[1]).unit("turns");
      case "seen" -> Checks.seen(sensor);
      case "triggered" -> Checks.triggered(sensor);
      case "triggered_for" -> Checks.triggeredFor(sensor, given[0]);
      case "triggered_and_released" ->
          sticky ? Checks.triggeredAndReleased(sensor).sticky() : Checks.triggeredAndReleased(sensor);
      case "beam_break" -> sticky ? Checks.beamBreak(sensor).sticky() : Checks.beamBreak(sensor);
      case "pressed" -> sticky ? Checks.pressed(sensor).sticky() : Checks.pressed(sensor);
      case "sensor_wiring" -> Checks.sensorWiring(sensor);
      case "can_wiring" -> Checks.canWiring(CANPort.CAN_S0);
      default -> throw new IllegalArgumentException("this runner doesn't know " + check.getKey());
    };
  }

  private static boolean is(Map<?, ?> about, String option) {
    return Boolean.TRUE.equals(about.get(option));
  }

  private void addStep(Map<?, ?> about) {
    var list = new Checklist("test", "Test");
    if (is(about, "command")) {
      var step = list.run("step", "Step", motion(m_mechanism.go("on")), button(), limit(about));
      if (about.containsKey("check")) {
        step.check(check(about));
      }
      if (is(about, "ask")) {
        step.ask("Well?");
      }
      if (is(about, "toggle")) {
        step.toggle();
      }
      if (is(about, "idle")) {
        step.idle(motion(m_mechanism.go("idle")));
      }
    } else {
      var step = list.watch("step", "Step", check(about));
      if (is(about, "ask")) {
        step.ask("Well?");
      }
      if (about.containsKey("limit")) {
        step.limit(limit(about));
      }
    }
    m_rb.add(list);
  }

  private void addPage(Map<?, ?> about) {
    var page = new Page("test", "Test");
    page.row(label("Test"));
    if (is(about, "idle")) {
      page.idle(motion(m_mechanism.go("idle")));
    }
    var control = page.control("On", motion(m_mechanism.go("on")), button(), limit(about));
    if (is(about, "toggle")) {
      control.toggle();
    }
    m_rb.add(page);
  }

  private static ControllerButton button() {
    return ControllerButton.of(0, Gamepad.Button.FACE_DOWN);
  }

  private static double limit(Map<?, ?> about) {
    return about.get("limit") instanceof Number limit ? limit.doubleValue() : 5;
  }

  /** What raptaboard sends. */
  private void dashboard() {
    if (!is(m_inputs, "dashboard")) {
      if (m_topic != null) {
        m_topic.close();
        m_topic = null;
      }
      return;
    }
    if (m_topic == null) {
      m_topic =
          m_onPage
              ? m_nt.getStringTopic("/raptaboard/OpenPage").publish(PubSubOption.SEND_ALL)
              : m_nt.getStringTopic("/raptaboard/Checklists/Run").publishEx("json", "{}", PubSubOption.SEND_ALL);
    }
    if (m_onPage) {
      m_topic.set(is(m_inputs, "open") ? "test" : "");
      return;
    }
    m_topic.set(
        Json.write(
            Map.of(
                "id", "run", "turn", m_turn, "path", List.of("test"), "step", "step",
                "open", m_inputs.get("open"), "answered", m_inputs.get("answered"))));
  }

  private void apply(Map<?, ?> entry) {
    for (var input : entry.entrySet()) {
      var name = (String) input.getKey();
      if (name.equals("at") || name.equals("expect")) {
        continue;
      }
      if (name.equals("cancel_all")) {
        m_scheduler.cancelAll();
        continue;
      }
      assertTrue(m_inputs.containsKey(name), "this runner doesn't know " + name);
      m_inputs.put(name, input.getValue());
      if (name.equals("open") && is(entry, "open")) {
        m_turn++;
      }
    }
    DriverStationSim.setRobotMode(
        switch ((String) m_inputs.get("mode")) {
          case "utility" -> RobotMode.UTILITY;
          case "teleop" -> RobotMode.TELEOPERATED;
          case "auto" -> RobotMode.AUTONOMOUS;
          default -> throw new IllegalArgumentException("this runner doesn't know " + m_inputs.get("mode"));
        });
    DriverStationSim.setEnabled(is(m_inputs, "enabled"));
    DriverStationSim.setFmsAttached(is(m_inputs, "fms"));
    plugIn(is(m_inputs, "plugged_in"));
    press("down", is(m_inputs, "plugged_in") && is(m_inputs, "button"));
    m_updates = is(m_inputs, "updates");
    dashboard();
  }

  private Map<String, Object> says() {
    return read(m_onPage ? "/raptaboard/PageControls" : "/raptaboard/Checklists/Step");
  }

  private String motor() {
    return m_mechanism.m_output.equals("stopped") ? "off" : m_mechanism.m_output;
  }

  private static double at(Object entry) {
    return ((Number) ((Map<?, ?>) entry).get("at")).doubleValue();
  }

  @ParameterizedTest(name = "{0} ({1})")
  @MethodSource("cases")
  void timeline(String name, String kind, Map<?, ?> about) {
    m_rb = raptaboard();
    m_mechanism = new Mechanism("Mechanism");
    var refuse = Command.InterruptionBehavior.CANCEL_INCOMING;
    new Trigger(() -> is(m_inputs, "taken"))
        .whileTrue(m_mechanism.go("taken").withInterruptBehavior(refuse));
    new Trigger(() -> is(m_inputs, "own_button")).whileTrue(m_mechanism.go("own_button"));
    m_onPage = kind.equals("page");
    var settings = (Map<?, ?>) about.get(kind);
    assertTrue(ABOUT.containsAll(settings.keySet()), "unknown: " + settings);
    if (m_onPage) {
      addPage(settings);
    } else {
      addStep(settings);
    }
    m_turn = 1;
    var timeline = (List<?>) about.get("timeline");
    for (int i = 0; i < timeline.size(); i++) {
      var entry = (Map<?, ?>) timeline.get(i);
      double began = at(entry);
      double end = i + 1 < timeline.size() ? at(timeline.get(i + 1)) : began + LAST;
      apply(entry);
      for (int loop = 1; loop <= Math.round((end - began) / LOOP); loop++) {
        loop();
        if (loop * LOOP >= SETTLED - 1e-9 && entry.get("expect") instanceof Map<?, ?> expect) {
          var says = says();
          var found = new HashMap<Object, Object>();
          expect.keySet().forEach(key -> found.put(key, key.equals("motor") ? motor() : says.get(key)));
          assertEquals(
              plain(expect),
              plain(found),
              String.format("%.2f s, after the entry at %s s", began + loop * LOOP, began));
        }
      }
    }
  }
}
