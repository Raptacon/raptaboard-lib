#include "raptaboard/elasticlib.h"

#include <cmath>
#include <format>
#include <string>
#include <string_view>

#include "Internal.hpp"

namespace raptaboard {

namespace detail {

static std::string_view LevelText(NotificationLevel level) {
  switch (level) {
    case NotificationLevel::INFO:
      return "INFO";
    case NotificationLevel::WARNING:
      return "WARNING";
    case NotificationLevel::ERROR:
      return "ERROR";
  }
  return "UNKNOWN";
}

ElasticSender::ElasticSender(wpi::nt::NetworkTableInstance nt)
    // Asking for the same tab twice counts twice.
    : m_tab{nt.GetStringTopic("/Elastic/SelectedTab")
                .Publish({.sendAll = true, .keepDuplicates = true})},
      m_notification{nt.GetStringTopic("/Elastic/RobotNotifications")
                         .Publish({.sendAll = true, .keepDuplicates = true})} {}

void ElasticSender::SendNotification(const Notification& notification) {
  // By hand: Elastic takes a whole number for the time only, and one with a
  // decimal point for the sizes only. json writes 350.0 as 350.
  m_notification.Set(std::format(
      "{{\"level\":\"{}\",\"title\":{},\"description\":{},\"displayTime\":{},"
      "\"width\":{}.0,\"height\":{}.0}}",
      LevelText(notification.level), json{notification.title}.to_string(),
      json{notification.description}.to_string(),
      std::llround(notification.displayTime.value()), notification.width,
      notification.height));
}

}  // namespace detail

namespace elastic {

static detail::ElasticSender& Sender() {
  static detail::ElasticSender sender{
      wpi::nt::NetworkTableInstance::GetDefault()};
  return sender;
}

void SendNotification(const Notification& notification) {
  Sender().SendNotification(notification);
}

void SelectTab(std::string_view tabName) { Sender().SelectTab(tabName); }

void SelectTab(int tabIndex) { SelectTab(std::to_string(tabIndex)); }

}  // namespace elastic

}  // namespace raptaboard
