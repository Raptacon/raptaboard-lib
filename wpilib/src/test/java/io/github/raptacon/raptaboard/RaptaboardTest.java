package io.github.raptacon.raptaboard;

import static io.github.raptacon.raptaboard.PageTest.mistake;
import static org.junit.jupiter.api.Assertions.assertArrayEquals;
import static org.junit.jupiter.api.Assertions.assertEquals;
import static org.junit.jupiter.api.Assertions.assertFalse;
import static org.junit.jupiter.api.Assertions.assertThrows;
import static org.junit.jupiter.api.Assertions.assertTrue;

import java.util.ArrayList;
import java.util.Arrays;
import java.util.List;
import java.util.Set;
import java.util.Map;
import org.junit.jupiter.api.AfterEach;
import org.junit.jupiter.api.BeforeEach;
import org.junit.jupiter.api.Test;
import org.wpilib.backend.NetworkTablesTelemetryBackend;
import org.wpilib.math.geometry.Pose2d;
import org.wpilib.simulation.AlertSim;
import org.wpilib.telemetry.TelemetryRegistry;

/** Values, menus, and what goes on when one of the robot's functions fails. */
// Tests written by Claude.
class RaptaboardTest extends Tables {
  /** The library as on a robot, where a failing sensor doesn't stop the code. */
  static final class OnARobot extends Failures {
    @Override
    boolean strict() {
      return false;
    }
  }

  private enum Mode {
    FAST
  }

  private double m_speed;
  private boolean m_works;

  static List<String> alerts() {
    return Arrays.stream(AlertSim.getActive()).map(alert -> alert.text).toList();
  }

  @BeforeEach
  void startTelemetry() {
    AlertSim.resetData();
    TelemetryRegistry.reset();
    TelemetryRegistry.registerBackend("", new NetworkTablesTelemetryBackend(m_nt, "/Telemetry"));
  }

  @AfterEach
  void stopTelemetry() {
    TelemetryRegistry.reset();
    AlertSim.resetData();
  }

  private double speed() {
    return m_speed;
  }

  private boolean works() {
    return m_works;
  }

  @Test
  void itSaysWhichLibraryItIs() {
    raptaboard();
    try (var library = m_nt.getStringTopic("/raptaboard/Library").subscribe("")) {
      assertEquals("raptaboardlib " + System.getProperty("raptaboard.version") + " (Java)", library.get());
    }
  }

  @Test
  void aNumberWithAUnit() {
    var rb = raptaboard();
    var speed = rb.publish("Shooter/speed", this::speed).unit("rpm");
    var gauge = Widgets.gauge(speed, 0, 10);
    assertEquals("/Telemetry/Shooter/speed", speed.topic());
    assertEquals(List.of("speed", speed.topic()), List.of(gauge.m_title, gauge.m_settings.get("topic")));
    assertFalse(m_nt.getTopic(speed.topic()).exists(), "nothing before the first update");
    m_speed = 2.5;
    rb.update();
    try (var shown = m_nt.getDoubleTopic(speed.topic()).subscribe(-1)) {
      assertEquals(2.5, shown.get());
    }
    assertEquals("\"rpm\"", m_nt.getTopic(speed.topic()).getProperty("unit"));
  }

  @Test
  void whatItCanSend() {
    var rb = raptaboard();
    rb.publish("whole", () -> Integer.valueOf(3));
    rb.publish("works", this::works);
    rb.publish("text", () -> "auto");
    rb.publish("mode", () -> Mode.FAST);
    rb.publish("numbers", () -> new double[] {1, 2.5});
    rb.publish("list", () -> List.of("a", "b"));
    rb.publish("pose", () -> new Pose2d());
    rb.publish("poses", () -> List.of(new Pose2d()));
    rb.publish("poseArray", () -> new Pose2d[] {new Pose2d()});
    rb.update();
    var types =
        Map.of(
            "whole", "double", "works", "boolean", "text", "string", "mode", "string", "numbers", "double[]",
            "list", "string[]", "pose", "struct:Pose2d", "poses", "struct:Pose2d[]", "poseArray", "struct:Pose2d[]");
    types.forEach((name, type) -> assertEquals(type, m_nt.getTopic("/Telemetry/" + name).getTypeString(), name));
    try (var mode = m_nt.getStringTopic("/Telemetry/mode").subscribe("")) {
      assertEquals("FAST", mode.get());
    }
  }

  @Test
  void anEmptyListWaitsForSomethingInIt() {
    var rb = raptaboard();
    var values = new ArrayList<String>();
    rb.publish("x", () -> values);
    rb.update();
    assertFalse(m_nt.getTopic("/Telemetry/x").exists());
    values.add("a");
    rb.update();
    try (var shown = m_nt.getStringArrayTopic("/Telemetry/x").subscribe(new String[] {"?"})) {
      assertArrayEquals(new String[] {"a"}, shown.get());
      values.clear();
      rb.update();
      assertArrayEquals(new String[0], shown.get(), "what was there is gone again");
    }
  }

  @Test
  void mistakesInValues() {
    var rb = raptaboard();
    rb.publish("x", this::speed);
    mistake("already a value named \"/x\"", () -> rb.publish("/x", this::speed));
    mistake("a name such as", () -> rb.publish("/", this::speed));
    mistake("goes under /Telemetry", () -> rb.publish("/Telemetry/y", this::speed));
  }

  @Test
  void oneThatFailsStopsTests() {
    var rb = raptaboard();
    rb.publish("x", () -> (String) null);
    var error = assertThrows(IllegalStateException.class, rb::update);
    assertTrue(error.getMessage().contains("publish(\"x\", ...)"), error.getMessage());
  }

  @Test
  void onARobotAValueThatComesAndGoesDoesntStopTheOthers() {
    var rb = new Raptaboard("", m_nt, () -> m_now, new OnARobot());
    rb.publish(
        "flaky",
        () -> {
          if (!m_works) {
            throw new IllegalStateException("CAN timeout");
          }
          return "fine";
        });
    rb.publish("speed", () -> m_speed);
    try (var flaky = m_nt.getStringTopic("/Telemetry/flaky").subscribe("");
        var speed = m_nt.getDoubleTopic("/Telemetry/speed").subscribe(-1)) {
      for (int i = 0; i < 3; i++) {
        m_works = false;
        m_speed = i;
        rb.update();
        assertEquals(List.of("Value \"flaky\" fails: IllegalStateException: CAN timeout"), alerts());
        assertEquals(i, speed.get());
        m_works = true;
        rb.update();
        assertEquals(List.of(), alerts());
        assertEquals("fine", flaky.get());
      }
    }
  }

  /** Nobody knows of a mistake like that. If there is one, the robot still drives. */
  @Test
  void onARobotAnErrorOfTheLibrarysOwnTurnsOffThatPart() {
    var calls = new ArrayList<Integer>();
    var rb =
        new Raptaboard(
            "",
            m_nt,
            () -> {
              calls.add(1);
              throw new IllegalStateException("no clock");
            },
            new OnARobot());
    rb.publish("speed", this::speed);
    rb.update();
    m_speed = 2;
    rb.update();
    assertEquals(2, calls.size(), "once for each part that needs it");
    var stopped = " stopped until the robot's code restarts: IllegalStateException: no clock";
    assertEquals(Set.of("Checklists" + stopped, "Page buttons" + stopped), Set.copyOf(alerts()));
    try (var speed = m_nt.getDoubleTopic("/Telemetry/speed").subscribe(-1)) {
      assertEquals(2, speed.get());
    }
  }

  @Test
  void menusComeAndGo() {
    var rb = raptaboard();
    rb.menu("Auto", Widgets.chooser("/Tunables/Auto mode/").hint("What runs"));
    var first = read("/raptaboard/Menus/auto");
    rb.menu("Code", Widgets.info("/Telemetry/Code/version").row(2).warn(true));
    assertEquals("/Tunables/Auto mode", first.get("topic"));
    rb.removeMenu("Auto");
    rb.removeMenu("Auto");
    assertFalse(m_nt.getTopic("/raptaboard/Menus/auto").exists());
    rb.menu("Auto", Widgets.checkbox("/Tunables/Auto").row(1));
    var again = read("/raptaboard/Menus/auto");
    assertEquals(
        List.of("checkbox", 1L, first.get("order")),
        List.of(again.get("kind"), again.get("row"), again.get("order")),
        "back in its old place");
  }

  @Test
  void aFullRow() {
    var rb = raptaboard();
    for (int i = 0; i < 6; i++) {
      rb.menu("Item " + i, Widgets.info("/a"));
    }
    mistake("row 3 is full", () -> rb.menu("Item 6", Widgets.info("/a")));
    rb.menu("Item 5", Widgets.info("/b")); // There already, so it only changes.
    assertEquals("/b", read("/raptaboard/Menus/item-5").get("topic"));
    rb.menu("Item 5", Widgets.info("/b").row(1));
    rb.menu("Item 6", Widgets.info("/a"));
  }

  @Test
  void mistakesInMenus() {
    var rb = raptaboard();
    mistake("letter or number", () -> rb.menu("", Widgets.info("/a")));
    mistake("at most 24", () -> rb.menu("x".repeat(25), Widgets.info("/a")));
    mistake("no row 4", () -> rb.menu("Auto", Widgets.info("/a").row(4)));
    mistake("at most 200", () -> rb.menu("Auto", Widgets.info("/a").hint("x".repeat(201))));
    mistake("full path", () -> Widgets.info("Telemetry/Code"));
  }
}
