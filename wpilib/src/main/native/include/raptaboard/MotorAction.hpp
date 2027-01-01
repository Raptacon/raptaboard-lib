#pragma once

#include <functional>

namespace raptaboard {

/**
 * Something that runs motors, for a checklist's step or a page's button. It
 * needs no command framework; Motion() in CommandsV2.hpp makes one of a
 * command.
 */
struct MotorAction {
  /// Starts it.
  std::function<void()> start;
  /// Goes on with it, once per loop.
  std::function<void()> loop;
  /// Whether it's done by itself.
  std::function<bool()> isFinished;
  /// Stops the motors; true if it was stopped before it was done.
  std::function<void(bool)> end;
};

}  // namespace raptaboard
