package io.github.raptacon.raptaboard;

import static org.junit.jupiter.api.Assertions.assertEquals;
import static org.junit.jupiter.api.Assertions.assertTrue;

import java.util.HashMap;
import java.util.List;
import java.util.Map;
import java.util.Set;
import java.util.stream.Stream;
import org.junit.jupiter.params.ParameterizedTest;
import org.junit.jupiter.params.provider.Arguments;
import org.junit.jupiter.params.provider.MethodSource;
import org.wpilib.networktables.PubSubOption;
import org.wpilib.networktables.StringPublisher;

/**
 * Plays the shared tests in {@code conformance/}, which say what the library does in every language. Its README
 * explains them. Only {@code checks.json} so far: {@code motors.json} needs steps that run motors.
 */
// Tests written by Claude.
class ConformanceTest extends Tables {
  private static final double LOOP = 0.02;
  private static final double SETTLED = 0.1;
  private static final double LAST = 0.5;
  private static final Set<String> INPUTS = Set.of("sensor", "open", "dashboard", "answered", "updates");

  private final Map<String, Object> m_inputs =
      new HashMap<>(Map.of("sensor", 0L, "open", true, "dashboard", true, "answered", false, "updates", true));
  private Raptaboard m_rb;
  private StringPublisher m_run;
  private int m_turn;

  static Stream<Arguments> cases() {
    var cases = (List<?>) Json.readObject("{\"cases\": " + file("checks.json") + "}").get("cases");
    return cases.stream().map(each -> (Map<?, ?>) each).map(each -> Arguments.of(each.get("name"), each));
  }

  private double number() {
    return ((Number) m_inputs.get("sensor")).doubleValue();
  }

  private boolean isOn() {
    return Boolean.TRUE.equals(m_inputs.get("sensor"));
  }

  private Check check(Map<?, ?> about) {
    var check = ((Map<?, ?>) about.get("check")).entrySet().iterator().next();
    var given = ((List<?>) check.getValue()).stream().mapToDouble(each -> ((Number) each).doubleValue()).toArray();
    boolean sticky = Boolean.TRUE.equals(about.get("sticky"));
    return switch ((String) check.getKey()) {
      case "within" -> Checks.within(this::number, given[0], given[1]).unit("rpm");
      case "moved" -> Checks.moved(this::number, given[0]).unit("turns");
      case "seen" -> Checks.seen(this::isOn);
      case "beam_break" -> sticky ? Checks.beamBreak(this::isOn).sticky() : Checks.beamBreak(this::isOn);
      case "pressed" -> sticky ? Checks.pressed(this::isOn).sticky() : Checks.pressed(this::isOn);
      default -> throw new IllegalArgumentException("this runner doesn't know " + check.getKey());
    };
  }

  private void addStep(Map<?, ?> about) {
    assertTrue(Set.of("check", "sticky", "ask", "limit").containsAll(about.keySet()), "unknown: " + about);
    var list = new Checklist("test", "Test");
    var step = list.watch("step", "Step", check(about));
    if (Boolean.TRUE.equals(about.get("ask"))) {
      step.ask("Well?");
    }
    if (about.get("limit") instanceof Number limit) {
      step.limit(limit.doubleValue());
    }
    m_rb.add(list);
  }

  /** What raptaboard sends. */
  private void dashboard() {
    if (m_inputs.get("dashboard").equals(false)) {
      if (m_run != null) {
        m_run.close();
        m_run = null;
      }
      return;
    }
    if (m_run == null) {
      m_run =
          m_nt.getStringTopic("/raptaboard/Checklists/Run").publishEx("json", "{}", PubSubOption.SEND_ALL);
    }
    m_run.set(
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
      assertTrue(INPUTS.contains(name), "this runner doesn't know " + name);
      m_inputs.put(name, input.getValue());
      if (name.equals("open") && input.getValue().equals(true)) {
        m_turn++;
      }
    }
    dashboard();
  }

  private static double at(Object entry) {
    return ((Number) ((Map<?, ?>) entry).get("at")).doubleValue();
  }

  @ParameterizedTest(name = "{0}")
  @MethodSource("cases")
  void timeline(String name, Map<?, ?> about) {
    m_rb = raptaboard();
    addStep((Map<?, ?>) about.get("step"));
    m_turn = 1;
    var timeline = (List<?>) about.get("timeline");
    for (int i = 0; i < timeline.size(); i++) {
      var entry = (Map<?, ?>) timeline.get(i);
      double began = at(entry);
      double end = i + 1 < timeline.size() ? at(timeline.get(i + 1)) : began + LAST;
      apply(entry);
      for (int loop = 1; loop <= Math.round((end - began) / LOOP); loop++) {
        m_now += LOOP;
        if (m_inputs.get("updates").equals(true)) {
          m_rb.update();
        }
        if (loop * LOOP >= SETTLED - 1e-9 && entry.get("expect") instanceof Map<?, ?> expect) {
          var says = read("/raptaboard/Checklists/Step");
          var found = new HashMap<Object, Object>();
          expect.keySet().forEach(key -> found.put(key, says.get(key)));
          assertEquals(
              plain(expect),
              plain(found),
              String.format("%.2f s, after the entry at %s s", began + loop * LOOP, began));
        }
      }
    }
  }
}
