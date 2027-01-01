package io.github.raptacon.raptaboard;

import java.util.ArrayList;
import java.util.Collection;
import java.util.List;
import java.util.TreeMap;
import org.wpilib.driverstation.RobotState;

/** When motors may be tested. No option turns these rules off. */
final class MotorRules {
  private MotorRules() {}

  /** Whether motors may be tested now: enabled in Utility mode, away from the field. */
  static boolean mayRun() {
    return RobotState.isUtilityEnabled() && !RobotState.isFMSAttached();
  }

  /** The controllers of the buttons that aren't plugged in, in the order of their numbers. */
  static List<String> unplugged(Collection<ControllerButton> buttons) {
    var missing = new TreeMap<Integer, String>();
    for (var button : buttons) {
      if (!button.isConnected()) {
        missing.put(button.port(), button.toPlugIn());
      }
    }
    return List.copyOf(missing.values());
  }

  /** What the operator has to do before motors can run, one action on each line. Empty when there's nothing. */
  static String toDoFirst(Collection<ControllerButton> buttons) {
    if (RobotState.isFMSAttached()) {
      return "Motors can't be tested on the field: the FMS is connected";
    }
    var actions = new ArrayList<String>();
    unplugged(buttons).forEach(controller -> actions.add("Plug in " + controller));
    if (!RobotState.isUtility()) {
      actions.add("Pick Utility mode in the Driver Station");
    }
    if (!mayRun()) {
      actions.add("Check that everyone is clear of the robot");
      actions.add("Click Enable in the Driver Station");
    }
    if (actions.size() == 1) {
      return actions.getFirst();
    }
    for (int i = 0; i < actions.size(); i++) {
      actions.set(i, (i + 1) + ". " + actions.get(i));
    }
    return String.join("\n", actions);
  }
}
