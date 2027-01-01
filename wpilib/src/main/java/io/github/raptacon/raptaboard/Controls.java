package io.github.raptacon.raptaboard;

import java.util.Locale;
import java.util.Map;
import java.util.function.BooleanSupplier;
import org.wpilib.driverstation.Gamepad;

/** The controllers' buttons, sticks and triggers, as raptaboard names them. */
final class Controls {
  /** How far a stick is pushed, or a trigger pulled, before it counts as used, of 1. */
  private static final double USED_FROM = 0.2;

  /** The controllers' numbers in the Driver Station go up to this. */
  private static final int LAST_PORT = 5;

  /** What an Xbox controller calls each button raptaboard can show. */
  private static final Map<Gamepad.Button, String> BUTTONS =
      Map.ofEntries(
          Map.entry(Gamepad.Button.FACE_DOWN, "A"),
          Map.entry(Gamepad.Button.FACE_RIGHT, "B"),
          Map.entry(Gamepad.Button.FACE_LEFT, "X"),
          Map.entry(Gamepad.Button.FACE_UP, "Y"),
          Map.entry(Gamepad.Button.LEFT_BUMPER, "Left bumper"),
          Map.entry(Gamepad.Button.RIGHT_BUMPER, "Right bumper"),
          Map.entry(Gamepad.Button.BACK, "Back"),
          Map.entry(Gamepad.Button.START, "Start"),
          Map.entry(Gamepad.Button.LEFT_STICK, "Left stick"),
          Map.entry(Gamepad.Button.RIGHT_STICK, "Right stick"),
          Map.entry(Gamepad.Button.DPAD_UP, "D-pad up"),
          Map.entry(Gamepad.Button.DPAD_DOWN, "D-pad down"),
          Map.entry(Gamepad.Button.DPAD_LEFT, "D-pad left"),
          Map.entry(Gamepad.Button.DPAD_RIGHT, "D-pad right"));

  /**
   * Something on a controller.
   *
   * @param place raptaboard's name for its place, such as {@code face_down}
   * @param label what's printed on an Xbox controller's
   * @param usual what a person does with it: {@code press}, {@code hold} or {@code move}
   */
  record Place(String place, String label, String usual) {}

  private Controls() {}

  static int checkPort(int port) {
    if (port < 0 || port > LAST_PORT) {
      throw new PageException("Controllers are numbered 0 to " + LAST_PORT + ", not " + port + ".");
    }
    return port;
  }

  static Place placeOf(Gamepad.Button button) {
    var label = BUTTONS.get(button);
    if (label == null) {
      throw new PageException("raptaboard can't show the button " + button.name() + ".");
    }
    return new Place(button.name().toLowerCase(Locale.ROOT), label, "press");
  }

  static Place placeOf(Gamepad.Axis axis) {
    return switch (axis) {
      case LEFT_X, LEFT_Y -> new Place("left_stick_move", "Left stick", "move");
      case RIGHT_X, RIGHT_Y -> new Place("right_stick_move", "Right stick", "move");
      case LEFT_TRIGGER -> new Place("left_trigger", "Left trigger", "hold");
      case RIGHT_TRIGGER -> new Place("right_trigger", "Right trigger", "hold");
    };
  }

  /** Reads whether a button is down. False with no controller there. It only looks. */
  static BooleanSupplier inUse(int port, Gamepad.Button button) {
    var pad = new Gamepad(port);
    return () -> pad.isConnected() && pad.getButton(button);
  }

  /** Reads whether a stick or trigger is moved. False with no controller there. It only looks. */
  static BooleanSupplier inUse(int port, Gamepad.Axis axis) {
    var pad = new Gamepad(port);
    BooleanSupplier used =
        switch (axis) {
          case LEFT_X, LEFT_Y -> () -> Math.hypot(pad.getLeftX(), pad.getLeftY()) > USED_FROM;
          case RIGHT_X, RIGHT_Y -> () -> Math.hypot(pad.getRightX(), pad.getRightY()) > USED_FROM;
          case LEFT_TRIGGER -> () -> pad.getLeftTrigger() > USED_FROM;
          case RIGHT_TRIGGER -> () -> pad.getRightTrigger() > USED_FROM;
        };
    return () -> pad.isConnected() && used.getAsBoolean();
  }
}
