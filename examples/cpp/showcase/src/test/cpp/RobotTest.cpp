#include <catch2/catch_test_macros.hpp>

#include "Robot.hpp"

// Starts the robot's code, so that a mistake in a page or checklist is found
// here and not on the robot.
// Tests written by Claude.
TEST_CASE("It starts") {
  Robot robot;
  robot.RobotPeriodic();
}
