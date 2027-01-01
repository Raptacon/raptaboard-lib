package io.github.raptacon.raptaboard;

import java.util.LinkedHashMap;
import java.util.Map;
import org.wpilib.driverstation.Gamepad;
import org.wpilib.driverstation.HIDDevice;

/**
 * The controller button a person holds to let a checklist's step, or a page, run motors.
 *
 * <p>The button goes the way driving does, from the Driver Station to the robot, so a dashboard that freezes can't keep a
 * motor running. Any controller works; it doesn't need to be one the robot code already uses.
 *
 * <pre>{@code
 * private static final ControllerButton A = ControllerButton.of(0, Button.FACE_DOWN).name("driver");
 * }</pre>
 */
public final class ControllerButton {
  private final int m_port;
  private final Gamepad.Button m_button;
  private final Controls.Place m_place;
  private final Gamepad m_pad;
  private String m_label;
  private String m_controller = "";

  private ControllerButton(int port, Gamepad.Button button) {
    m_port = Controls.checkPort(port);
    m_button = button;
    m_place = Controls.placeOf(button);
    m_pad = new Gamepad(port);
    m_label = m_place.label();
  }

  /**
   * Picks a button by its controller's number.
   *
   * @param port the controller's number in the Driver Station
   * @param button the button: {@code FACE_DOWN} is A on an Xbox controller
   * @return the button
   */
  public static ControllerButton of(int port, Gamepad.Button button) {
    return new ControllerButton(port, button);
  }

  /**
   * Picks a button of a controller your code has.
   *
   * @param controller the WPILib controller. One for commands, such as a {@code CommandGamepad}, has it inside: give
   *     {@code driver.getHID().getHID()}
   * @param button the button: {@code FACE_DOWN} is A on an Xbox controller
   * @return the button
   */
  public static ControllerButton of(HIDDevice controller, Gamepad.Button button) {
    return of(controller.getHID().getPort(), button);
  }

  /**
   * Says what's printed on it, such as {@code "Cross"}. Left out, the Xbox name.
   *
   * @param label the text
   * @return this
   */
  public ControllerButton label(String label) {
    m_label = label.strip();
    return this;
  }

  /**
   * Says what people call the controller, such as {@code "driver"}. Left out, it's called by its number.
   *
   * @param name the name
   * @return this
   */
  public ControllerButton name(String name) {
    m_controller = name.strip();
    return this;
  }

  /** The button and its controller, for the operator, such as {@code A on controller 0}. */
  @Override
  public String toString() {
    return m_label + " on " + controller();
  }

  private String controller() {
    return m_controller.isEmpty() ? "controller " + m_port : "the " + m_controller + " controller";
  }

  /** Its controller with its number, for plugging it in. */
  String toPlugIn() {
    return m_controller.isEmpty() ? controller() : controller() + " (" + m_port + ")";
  }

  int port() {
    return m_port;
  }

  boolean isSameAs(ControllerButton other) {
    return m_port == other.m_port && m_button == other.m_button;
  }

  boolean isConnected() {
    return m_pad.isConnected();
  }

  boolean isPressed() {
    return m_pad.getButton(m_button);
  }

  Map<String, Object> toMap() {
    var shown = new LinkedHashMap<String, Object>();
    shown.put("port", m_port);
    shown.put("button", m_place.place());
    shown.put("label", m_label);
    if (!m_controller.isEmpty()) {
      shown.put("name", m_controller);
    }
    return shown;
  }
}
