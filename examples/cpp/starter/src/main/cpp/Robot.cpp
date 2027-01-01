#include "Robot.hpp"

#include <wpi/system/RobotController.hpp>

using namespace raptaboard;

static double Volts() {
  return wpi::RobotController::GetBatteryVoltage().value();
}

Robot::Robot() {
  auto battery = rb.Publish("Battery", Volts, {.unit = "V"});

  // In raptaboard, turn on "Robot pages" to see it.
  Page page{"driving", "Driving"};
  page.Row(Graph(battery, {.size = {6, 3}}));
  page.Row(Slider("/Tunables/Top speed", 0, 1));
  rb.Add(page);

  // In raptaboard, press "Checklists" to start it.
  Checklist before{"before-match", "Before a match", {.when = When::MATCH}};
  before.Confirm("bumpers", "Bumpers are tight",
                 {.text = "Pull on each corner."});
  before.Watch("battery", "The battery is charged",
               Within(Volts, 12.75, 0.75, {.unit = "V"}), {.limit = 10_s});
  rb.Add(before);
}

void Robot::RobotPeriodic() { rb.Update(); }

#ifndef RUNNING_WPILIB_TESTS
int main() { return wpi::StartRobot<Robot>(); }
#endif
