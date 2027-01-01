#pragma once

#include <stdexcept>

namespace raptaboard {

/// A mistake in a page, widget or menu, found while it's made or added.
class PageError : public std::invalid_argument {
 public:
  using std::invalid_argument::invalid_argument;
};

/// A mistake in a checklist, found while it's made or added.
class ChecklistError : public std::invalid_argument {
 public:
  using std::invalid_argument::invalid_argument;
};

}  // namespace raptaboard
