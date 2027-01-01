#include <string>
#include <vector>

#include <catch2/catch_test_macros.hpp>
#include <wpi/nt/NetworkTableInstance.hpp>
#include <wpi/nt/StringTopic.hpp>

#include "raptaboard/elasticlib.h"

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
