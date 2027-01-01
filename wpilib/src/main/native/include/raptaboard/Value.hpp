#pragma once

#include <concepts>
#include <string>
#include <string_view>
#include <utility>

namespace raptaboard {

/**
 * A value that the robot sends, from Raptaboard::Publish. It isn't the number:
 * it says which topic a widget should show.
 */
class Value {
 public:
  /// The topic, such as "/Telemetry/Shooter/speed".
  const std::string& Topic() const { return m_topic; }

 private:
  friend class Raptaboard;
  explicit Value(std::string topic) : m_topic{std::move(topic)} {}
  std::string m_topic;
};

/**
 * What a widget shows: a topic's full path, such as "/Telemetry/Arm/angle", or
 * a Value. Both turn into one by themselves.
 */
class TopicPath {
 public:
  // NOLINTNEXTLINE(google-explicit-constructor)
  TopicPath(const Value& value) : m_path{value.Topic()} {}

  template <std::convertible_to<std::string_view> T>
  // NOLINTNEXTLINE(google-explicit-constructor)
  TopicPath(const T& path) : m_path{std::string_view{path}} {}

  const std::string& Path() const { return m_path; }

 private:
  std::string m_path;
};

}  // namespace raptaboard
