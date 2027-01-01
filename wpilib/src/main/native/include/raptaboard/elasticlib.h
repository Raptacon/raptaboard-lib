#pragma once

#include <string>
#include <string_view>

#include <wpi/units/time.hpp>

namespace raptaboard::elastic {

/// How serious a notification is.
enum class NotificationLevel { INFO, WARNING, ERROR };

/// A message over the dashboard.
struct Notification {
  /// As the display time: it stays until it's closed.
  static constexpr wpi::units::millisecond_t NO_AUTO_DISMISS{0};

  /// As the height: as high as the text needs.
  static constexpr int AUTOMATIC_HEIGHT = -1;

  NotificationLevel level = NotificationLevel::INFO;
  std::string title{};
  std::string description{};
  wpi::units::millisecond_t displayTime{3000};
  /// In pixels.
  int width = 350;
  /// In pixels.
  int height = AUTOMATIC_HEIGHT;
};

/// Shows a message over the dashboard.
void SendNotification(const Notification& notification);

/**
 * Shows a tab of the dashboard. If there's none with this name, nothing
 * changes.
 *
 * @param tabName the tab's name, or its place counted from 0, such as "2"
 */
void SelectTab(std::string_view tabName);

/**
 * Shows a tab of the dashboard. If there are fewer, nothing changes.
 *
 * @param tabIndex the tab's place, counted from 0
 */
void SelectTab(int tabIndex);

}  // namespace raptaboard::elastic

// ElasticLib's own name for it, so code written for that compiles unchanged.
namespace elastic = raptaboard::elastic;
