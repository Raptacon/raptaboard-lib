#include "Robot.hpp"

#include <wpi/commands2/CommandScheduler.hpp>

Robot::Robot() {
  controller.RightBumper().WhileTrue(feeder.Feed());

  autoMode.AddDefault("Do nothing", "nothing");
  autoMode.Add("Drive out", "drive");
  wpi::tunables::Publish("Auto", autoMode);

  rb.Add(page);
  rb.Add(afterMatch);
  dashboard::AddMenus(rb);
}

void Robot::RobotPeriodic() {
  wpi::cmd::CommandScheduler::GetInstance().Run();
  rb.Update();
}

void Robot::UtilityStart() { rb.SelectTab(page); }

void Robot::TeleopEnd() {
  rb.Offer(afterMatch);
  rb.SendNotification(
      {.title = "Match over", .description = "Time for the checklist"});
}

#ifndef RUNNING_WPILIB_TESTS
int main() { return wpi::StartRobot<Robot>(); }
#endif
