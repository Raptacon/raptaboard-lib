#pragma once

// Commands v2 for raptaboard. All of it is in this header, so a robot project
// without Commands v2 leaves it out and has nothing missing.

#include <memory>
#include <utility>

#include <wpi/commands2/Command.hpp>
#include <wpi/commands2/CommandPtr.hpp>

#include "raptaboard/MotorAction.hpp"

namespace raptaboard {

/**
 * Hands a command to raptaboard, to run its motors.
 *
 * @param command the command, made for this use only
 * @return what a step or a page's button runs
 */
inline MotorAction Motion(wpi::cmd::CommandPtr&& command) {
  auto kept = std::make_shared<wpi::cmd::CommandPtr>(std::move(command));
  return {.start = [kept] { kept->get()->Initialize(); },
          .loop = [kept] { kept->get()->Execute(); },
          .isFinished = [kept] { return kept->get()->IsFinished(); },
          .end = [kept](bool interrupted) { kept->get()->End(interrupted); }};
}

}  // namespace raptaboard
