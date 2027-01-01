package io.github.raptacon.raptaboard;

import static io.github.raptacon.raptaboard.PageTest.mistake;
import static io.github.raptacon.raptaboard.Widgets.label;
import static org.junit.jupiter.api.Assertions.assertEquals;

import java.util.List;
import java.util.Map;
import org.junit.jupiter.api.AfterEach;
import org.junit.jupiter.api.BeforeEach;
import org.junit.jupiter.api.Test;
import org.wpilib.driverstation.Gamepad;
import org.wpilib.hardware.hal.HAL;
import org.wpilib.simulation.DriverStationSim;
import org.wpilib.simulation.GamepadSim;

/** What the robot's own buttons do, above a page. */
// Tests written by Claude.
class HintTest extends Tables {
  private GamepadSim m_pad;

  @BeforeEach
  void startController() {
    HAL.initialize();
    DriverStationSim.resetData();
    DriverStationSim.setDsAttached(true);
    m_pad = new GamepadSim(0);
    plugIn(true);
  }

  @AfterEach
  void stopController() {
    DriverStationSim.resetData();
    DriverStationSim.notifyNewData();
  }

  private void plugIn(boolean there) {
    m_pad.setButtonsAvailable(there ? 0x7FFF : 0);
    m_pad.setAxesAvailable(there ? 0x3F : 0);
    m_pad.setPOVsAvailable(there ? 1 : 0);
  }

  private static Page page() {
    var page = new Page("mine", "Mine");
    page.row(label("X"));
    page.hint("Lights", Gamepad.Button.FACE_UP, 0);
    page.hint("Drive", Gamepad.Axis.LEFT_Y, new Gamepad(0));
    page.hint("Shoot", Gamepad.Axis.RIGHT_TRIGGER, 0);
    page.hint("Not plugged in", Gamepad.Button.FACE_UP, new Gamepad(1)).how(Hint.How.TOGGLE);
    return page;
  }

  @Test
  void whatTheDashboardGets() {
    var hints = (List<?>) page().toMap().get("controls");
    assertEquals(List.of("press", "move", "hold", "toggle"), hints.stream().map(each -> ((Map<?, ?>) each).get("control")).toList());
    assertEquals(
        Map.of("button", "face_up", "label", "Y", "port", 1), ((Map<?, ?>) hints.get(3)).get("controller"));
  }

  @Test
  void theOnesInUseAreSaidOnlyForTheOpenPage() {
    var rb = raptaboard();
    var page = page();
    rb.add(page);
    m_pad.setFaceUpButton(true);
    assertEquals(Map.of(), state(rb));
    try (var open = m_nt.getStringTopic("/raptaboard/OpenPage").publish()) {
      open.set("mine");
      assertEquals(Map.of("page", "mine", "pressed", List.of(0L)), state(rb));
      m_pad.setFaceUpButton(false);
      m_pad.setLeftY(0.1);
      assertEquals(Map.of(), state(rb), "a stick is never quite still");
      m_pad.setLeftY(-0.5);
      m_pad.setRightTriggerAxis(0.9);
      assertEquals(Map.of("page", "mine", "pressed", List.of(1L, 2L)), state(rb));
      plugIn(false);
      assertEquals(Map.of(), state(rb));
      plugIn(true);
      rb.remove(page);
      assertEquals(Map.of(), state(rb));
      rb.add(page);
      assertEquals(Map.of("page", "mine", "pressed", List.of(1L, 2L)), state(rb));
    }
    assertEquals(Map.of(), state(rb), "raptaboard has gone");
  }

  private Map<String, Object> state(Raptaboard rb) {
    DriverStationSim.notifyNewData();
    rb.update();
    return read("/raptaboard/PageControls");
  }

  @Test
  void mistakes() {
    var page = new Page("p", "P");
    mistake("needs a title", () -> page.hint(" ", Gamepad.Button.FACE_UP, 0));
    mistake("numbered 0 to 5", () -> page.hint("X", Gamepad.Button.FACE_UP, 6));
    mistake("numbered 0 to 5", () -> page.hint("X", Gamepad.Axis.LEFT_X, -1));
    mistake("can't show the button GUIDE", () -> page.hint("X", Gamepad.Button.GUIDE, 0));
  }
}
