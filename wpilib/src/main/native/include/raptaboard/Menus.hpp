#pragma once

#include <string>

#include "raptaboard/Value.hpp"

namespace raptaboard {

/// What a menu, checkbox or label at the top of the window can have.
struct MenuOptions {
  /// Shown when the mouse is over it.
  std::string hint{};
  /// 1, 2 or 3. 1 and 2 are larger and take two each, 3 takes six.
  int row = 3;
  /// Stands out, for what the drive team has to notice.
  bool warn = false;
};

/// For Raptaboard::Menu.
struct MenuItem {
  std::string kind;
  std::string topic;
  MenuOptions options;
};

/// A menu that picks one of a chooser's options.
MenuItem Chooser(const TopicPath& topic, const MenuOptions& options = {});

/// A checkbox for a boolean.
MenuItem Checkbox(const TopicPath& topic, const MenuOptions& options = {});

/// Shows a value, such as which code is on the robot.
MenuItem Info(const TopicPath& topic, const MenuOptions& options = {});

}  // namespace raptaboard
