#pragma once

#include <raptaboard/Raptaboard.hpp>
#include <wpi/framework/TimedRobot.hpp>
#include <wpi/tunables/Tunables.hpp>

/**
 * The smallest useful robot: a page and a checklist for raptaboard. It needs no
 * hardware.
 *
 * Start it with ./gradlew simulateNative, or "Simulate Robot Code" in VS Code,
 * and connect raptaboard to the simulator.
 */
class Robot : public wpi::TimedRobot {
 public:
  Robot();
  void RobotPeriodic() override;

 private:
  /// A number that the dashboard can change. Robot code reads it with
  /// topSpeed.Get().
  wpi::tunables::Tunable<double> topSpeed =
      wpi::tunables::Add<double>("Top speed", 0.5);

  raptaboard::Raptaboard rb;
};
