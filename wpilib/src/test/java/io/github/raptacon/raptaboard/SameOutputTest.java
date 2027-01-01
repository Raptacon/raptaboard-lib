package io.github.raptacon.raptaboard;

import static io.github.raptacon.raptaboard.Checks.beamBreak;
import static io.github.raptacon.raptaboard.Checks.moved;
import static io.github.raptacon.raptaboard.Checks.pressed;
import static io.github.raptacon.raptaboard.Checks.seen;
import static io.github.raptacon.raptaboard.Checks.within;
import static io.github.raptacon.raptaboard.Widgets.*;
import static io.github.raptacon.raptaboard.commandsv2.Motions.motion;
import static org.junit.jupiter.api.Assertions.assertEquals;

import java.util.List;
import java.util.Map;
import java.util.TreeSet;
import org.junit.jupiter.api.Test;
import org.wpilib.command2.Subsystem;
import org.wpilib.driverstation.Gamepad;
import org.wpilib.networktables.MultiSubscriber;
import org.wpilib.units.Units;

/**
 * Builds the sample that every language builds, and compares it with {@code conformance/output.json}. Python's, in
 * {@code python/tests/test_same_output.py}, writes that file: change both together.
 */
// Tests written by Claude.
class SameOutputTest extends MotorTables {
  private static final String SETPOINT = "/Tunables/Flywheel/setpoint";
  private static final String SPEED = "/Telemetry/Flywheel/speed";

  private static Page widgetsPage() {
    var page = new Page("widgets", "Every widget");
    page.row(
        graph(SPEED, line(SETPOINT, "Wanted").color("#FF8800"), line("/a/b"))
            .title("Speed")
            .size(6, 3)
            .setting("time_displayed", 10.0));
    page.row(graph(SPEED), gauge(SPEED, 0, 6000), slider(SETPOINT, 0, 6000).setting("step", 50));
    page.row(
        label("Hands clear").setting("background_color", "#224466"),
        text("/Telemetry/mode"),
        number("/a/count", 0));
    page.row(number("/a/angle", 1, "rad", "deg"), number("/a/volts", 2, "V").title("Battery"));
    page.row(
        light("/a/on"), toggleSwitch("/a/on"), toggleButton("/a/on"), heading("/a/yaw"), text("/a/selected/tune"));
    page.row(
        table("/a/offsets"),
        table("/a/poses").dataType("struct:Pose2d[]"),
        pid("/Tunables/pid"),
        command("/Tunables/run"));
    page.row(camera("Front Camera"), field("/Telemetry/pose"), widget("Alerts", "/Telemetry/Alerts"));
    page.row(widget("SwerveDrive", "/a/drive"), widget("Mechanism2d", "/a/arm"), widget("Driver Station", "/a/ds"));
    page.row(widget("Battery", "/Telemetry/volts").setting("low_below", 11.0), light("/a/far").at(20, 1.5));
    return page;
  }

  private static Page keysPage() {
    var page = new Page("keys", "Keys and hints");
    page.row(label("Keys"));
    page.deck(
        choices(SETPOINT, choice("Slow", 1000), choice("Fast", 4000)),
        step(SETPOINT, 100, 0, 6000),
        step(SETPOINT, -0.5),
        setKey("/a/go", true, "Go"),
        toggleKey("/a/on"),
        gauge(SPEED, 0, 6000).optional(),
        gauge(SPEED, 0, 6000).size(2, 2).optional());
    page.deckFor("neo", holdKey("/a/hold").at(1, 1), label("First"));
    page.hint("Run the intake", Gamepad.Button.FACE_RIGHT, 1).name("mechanisms").how(Hint.How.HOLD);
    page.hint("Drive", Gamepad.Axis.LEFT_Y, 0);
    page.hint("Shoot", Gamepad.Axis.RIGHT_TRIGGER, 0).label("R2");
    return page;
  }

  private static Motion nothing(Subsystem roller) {
    return motion(roller.run(() -> {}));
  }

  private static Page controlsPage(Subsystem roller) {
    var page = new Page("controls", "Controls and a hint");
    page.row(label("Hands clear"));
    page.hint("Lights", Gamepad.Button.FACE_UP, 0);
    page.control("In", nothing(roller), ControllerButton.of(0, Gamepad.Button.FACE_DOWN), 2.5);
    var other = ControllerButton.of(new Gamepad(1), Gamepad.Button.DPAD_LEFT).label("Left").name("driver");
    page.control("Out", nothing(roller), other, Units.Minutes.of(1)).toggle();
    page.idle(nothing(roller));
    return page;
  }

  private static Checklist lists(Page page, Subsystem roller) {
    var feeder =
        new Checklist("feeder", "Feeder").when(When.REPAIR).text("On blocks.").skipReasons("Feeder is off");
    feeder.watch("beam", "Block the beam", beamBreak(() -> false)).ask("Does it show broken?").limit(30);
    feeder.watch("switch", "Press the switch", pressed(() -> false)).text("The lower one.").acknowledge(false);
    feeder.watch("turn", "Turn the wheel", moved(() -> 0, 1).unit("turns")).page(page);
    feeder.watch("volts", "Battery", within(() -> 0, 12.5, 0.5)).widgets(graph("/a/volts")).limit(60.5);
    feeder
        .watch("camera", "Plug it in", seen(() -> false))
        .ask("Is it sharp?")
        .verdict(Verdict.OPERATOR)
        .widgets();

    var spin = ControllerButton.of(0, Gamepad.Button.RIGHT_BUMPER);
    feeder.run("spin", "Spin it", nothing(roller), spin, 5).check(within(() -> 0, 2000, 50).unit("rpm"));
    feeder.run("look", "Watch it", nothing(roller), spin, 20).toggle().ask("Is it straight?");

    var after = new Checklist("after-match", "After a match").when(When.MATCH).version("3").page(page);
    after.confirm("look", "Nothing loose").text("Walk round it.").live("/a/b").skipReasons("Too dark");
    after
        .confirm("graph", "Look at it")
        .widgets(graph("/a/b").setting("time_displayed", 5.0), light("/a/on"));
    after.enter("battery", "Battery's voltage").unit("V").range(0, 15);
    after.enter("tires", "Wear").choices("Good", "Worn");
    after.enter("notes", "Notes").words();
    after.sublist(feeder).skipReasons("Not now");
    return after;
  }

  @Test
  void theSampleIsTheSameInEveryLanguage() {
    try (var everything = new MultiSubscriber(m_nt, new String[] {"/raptaboard/"})) {
      var rb = new Raptaboard("main @ 4a40603", m_nt, () -> 0);
      var roller = new Mechanism("Roller");
      var page = widgetsPage();
      rb.add(page);
      rb.add(keysPage());
      rb.add(controlsPage(roller));
      rb.add(lists(page, roller));
      rb.menu("Auto mode", chooser("/Tunables/Auto/").hint("What autonomous runs"));
      rb.menu("Slow", checkbox("/Tunables/Slow"));
      rb.menu("Code", info("/Telemetry/Code/version").row(1).warn(true));

      var expected = Json.readObject(file("output.json"));
      var sent = new TreeSet<String>();
      for (var topic : m_nt.getTopics()) {
        var name = topic.getName();
        if (List.of("Pages", "Checklists/Lists", "Menus").stream()
            .anyMatch(part -> name.startsWith("/raptaboard/" + part + "/"))) {
          sent.add(name);
        }
      }
      assertEquals(new TreeSet<>(expected.keySet()), sent);
      for (var name : sent) {
        same(name, expected.get(name), read(name));
      }
    }
  }

  /** Compares part by part, so that a difference says where it is. */
  private static void same(String where, Object expected, Object found) {
    if (expected instanceof Map<?, ?> map && found instanceof Map<?, ?> other) {
      assertEquals(new TreeSet<>(map.keySet()), new TreeSet<>(other.keySet()), where);
      map.forEach((key, value) -> same(where + " > " + key, value, other.get(key)));
    } else if (expected instanceof List<?> list && found instanceof List<?> other) {
      assertEquals(list.size(), other.size(), where);
      for (int i = 0; i < list.size(); i++) {
        same(where + " > " + i, list.get(i), other.get(i));
      }
    } else {
      assertEquals(plain(expected), plain(found), where);
    }
  }
}
