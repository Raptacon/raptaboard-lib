#include <string>
#include <vector>

#include "Tables.hpp"
#include "raptaboard/elasticlib.h"

// The same calls, defaults and messages as ElasticLib's own files.
// Tests written by Claude.

TEST_CASE("A tab asked for twice counts twice") {
  auto asked = wpi::nt::NetworkTableInstance::GetDefault()
                   .GetStringTopic("/Elastic/SelectedTab")
                   .Subscribe("", {.sendAll = true, .keepDuplicates = true});
  elastic::SelectTab("Climb");
  elastic::SelectTab("Climb");
  elastic::SelectTab(2);
  std::vector<std::string> names;
  for (auto& each : asked.ReadQueue()) {
    names.push_back(each.value);
  }
  CHECK(names == std::vector<std::string>{"Climb", "Climb", "2"});
}

TEST_CASE("A message") {
  auto messages = wpi::nt::NetworkTableInstance::GetDefault()
                      .GetStringTopic("/Elastic/RobotNotifications")
                      .Subscribe("");
  elastic::SendNotification({.level = elastic::NotificationLevel::ERROR,
                             .title = "Brown\"out",
                             .description = "7 V",
                             .displayTime = 500_ms,
                             .width = 400});
  // Elastic takes a whole number for the time only, and one with a decimal
  // point for the sizes only.
  CHECK(messages.Get() ==
        R"({"level":"ERROR","title":"Brown\"out","description":"7 V",)"
        R"("displayTime":500,"width":400.0,"height":-1.0})");
  elastic::SendNotification({});
  CHECK(messages.Get() == R"({"level":"INFO","title":"","description":"",)"
                          R"("displayTime":3000,"width":350.0,"height":-1.0})");
  elastic::SendNotification(
      {.level = elastic::NotificationLevel::WARNING,
       .displayTime = elastic::Notification::NO_AUTO_DISMISS,
       .height = 90});
  CHECK(messages.Get() == R"({"level":"WARNING","title":"","description":"",)"
                          R"("displayTime":0,"width":350.0,"height":90.0})");
}

TEST_CASE("The same from Raptaboard") {
  raptaboard::Tables tables;
  auto rb = tables.MakeRaptaboard();
  rb.SendNotification({.title = "Hi", .displayTime = 1.5_s});
  auto sent = tables.m_nt.GetStringTopic("/Elastic/RobotNotifications")
                  .Subscribe("")
                  .Get();
  CHECK(sent == R"({"level":"INFO","title":"Hi","description":"",)"
                R"("displayTime":1500,"width":350.0,"height":-1.0})");
}
