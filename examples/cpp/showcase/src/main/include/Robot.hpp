#pragma once

#include <string>

#include <raptaboard/Raptaboard.hpp>
#include <wpi/commands2/button/CommandGamepad.hpp>
#include <wpi/framework/TimedRobot.hpp>
#include <wpi/tunables/Selectable.hpp>
#include <wpi/tunables/Tunables.hpp>

#include "Dashboard.hpp"
#include "Feeder.hpp"
#include "Flywheel.hpp"

/**
 * A robot with one of everything the library does. Its flywheel and feeder are
 * pretend, so it needs no hardware.
 *
 * Start it with ./gradlew simulateNative, and connect raptaboard to the
 * simulator. To spin the flywheel: open the Flywheel page, enable the robot in
 * Utility mode, and hold A on controller 0.
 */
class Robot : public wpi::TimedRobot {
 public:
  Robot();
  void RobotPeriodic() override;
  void UtilityStart() override;
  void TeleopEnd() override;

 private:
  wpi::tunables::Selectable<std::string> autoMode;
  wpi::tunables::Tunable<bool> slow =
      wpi::tunables::Add<bool>("Slow driving", false);

  Flywheel flywheel;
  Feeder feeder;
  wpi::cmd::CommandGamepad controller{dashboard::OPERATOR};
  raptaboard::Raptaboard rb;
  raptaboard::Page page = dashboard::FlywheelPage(rb, flywheel, feeder);
  raptaboard::Checklist afterMatch =
      dashboard::AfterMatchList(flywheel, dashboard::FeederList(feeder), page);
};
