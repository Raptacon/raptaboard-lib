#pragma once

// What the tests share. Written by Claude.

#include <fstream>
#include <iterator>
#include <string>
#include <string_view>
#include <vector>

#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers_exception.hpp>
#include <catch2/matchers/catch_matchers_string.hpp>
#include <wpi/nt/NetworkTableInstance.hpp>
#include <wpi/nt/StringTopic.hpp>
#include <wpi/simulation/AlertSim.hpp>
#include <wpi/units/time.hpp>
#include <wpi/util/json.hpp>

#include "Internal.hpp"
#include "raptaboard/Raptaboard.hpp"

/// The call throws, and says this.
#define MISTAKE(says, ...) \
  CHECK_THROWS_WITH(__VA_ARGS__, Catch::Matchers::ContainsSubstring(says))

namespace raptaboard {

using detail::json;

inline json Parse(std::string_view text) { return json::parse_or_throw(text); }

inline std::string ReadFile(const std::string& path) {
  std::ifstream file{path};
  REQUIRE(file);
  return {std::istreambuf_iterator<char>{file}, {}};
}

/// One of the files that every language's tests share.
inline std::string SharedFile(const std::string& name) {
  return ReadFile(std::string{RAPTABOARD_CONFORMANCE} + "/" + name);
}

inline std::vector<std::string> Alerts() {
  std::vector<std::string> texts;
  for (const auto& alert : wpi::sim::AlertSim::GetActive()) {
    texts.push_back(alert.text);
  }
  return texts;
}

/// NetworkTables of its own for each test, with nothing on the network.
class Tables {
 public:
  Tables() : m_nt{wpi::nt::NetworkTableInstance::Create()} {
    m_nt.StartLocal();
  }
  ~Tables() { wpi::nt::NetworkTableInstance::Destroy(m_nt); }

  Raptaboard MakeRaptaboard(std::string_view code = "") {
    return Raptaboard{code, m_nt, [this] { return m_now; }};
  }

  /// As on a robot, where a failing sensor doesn't stop the code.
  Raptaboard OnARobot() {
    return detail::Access::Make("", m_nt, [this] { return m_now; }, false);
  }

  /// The JSON of a topic. Empty if it isn't there.
  json Read(std::string_view topic) {
    return Parse(m_nt.GetStringTopic(topic).SubscribeEx("json", "{}").Get());
  }

  bool Exists(std::string_view topic) { return m_nt.GetTopic(topic).Exists(); }

  wpi::nt::NetworkTableInstance m_nt;
  /// The time for the library.
  wpi::units::second_t m_now{0};
};

inline json ToJson(const Page& page) {
  return detail::Access::Data(page).ToJson();
}

/// Compares part by part, so that a difference says where it is.
inline void CheckSame(const std::string& where, const json& expected,
                      const json& found) {
  INFO(where);
  if (expected.is_object() && found.is_object()) {
    for (const auto& [key, value] : expected.get_object()) {
      INFO("has " << key);
      REQUIRE(found.contains(key));
      CheckSame(where + " > " + key, value, found.at(key));
    }
    for (const auto& [key, value] : found.get_object()) {
      INFO("more than expected: " << key);
      CHECK(expected.contains(key));
    }
  } else if (expected.is_array() && found.is_array()) {
    REQUIRE(expected.get_array().size() == found.get_array().size());
    for (size_t i = 0; i < expected.get_array().size(); ++i) {
      CheckSame(where + " > " + std::to_string(i), expected.at(i), found.at(i));
    }
  } else if (expected.is_number() && found.is_number()) {
    // 1 and 1.0 are equal, as they are in JSON.
    CHECK(expected.get_number() == found.get_number());
  } else {
    CHECK(expected.to_string() == found.to_string());
  }
}

inline void CheckSame(std::string_view expected, const json& found) {
  CheckSame("", Parse(expected), found);
}

}  // namespace raptaboard
