#pragma once

#include <concepts>
#include <limits>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include <wpi/util/json.hpp>

#include "raptaboard/Value.hpp"

namespace raptaboard {

namespace detail {
struct Access;
}  // namespace detail

/// How many cells of the grid something takes.
struct Cells {
  double columns = std::numeric_limits<double>::quiet_NaN();
  double rows = std::numeric_limits<double>::quiet_NaN();
};

/// A place on the grid, counted from 0 at the top left.
struct Place {
  double column = std::numeric_limits<double>::quiet_NaN();
  double row = std::numeric_limits<double>::quiet_NaN();
};

/// raptaboard's own settings, by name: {{"time_displayed", 10.0}}.
using Settings = std::vector<std::pair<std::string, wpi::util::json>>;

/// What every widget and key can have. Leave out what should stay as usual.
struct WidgetOptions {
  /// Shown above it. Usually the last part of its topic.
  std::optional<std::string> title{};
  /// How many cells it takes, such as {4, 3}.
  Cells size{};
  /// Where it goes, instead of next in its row, such as {0, 2}.
  Place at{};
  /// The topic's type, such as "struct:Pose2d", where it has to be given.
  std::string dataType{};
  /// Any other setting of the widget. A name it doesn't have is a PageError.
  Settings settings{};
  /// For a key: leave it off a Stream Deck that hasn't room for it.
  bool optional = false;
};

namespace detail {
struct WidgetData {
  std::string kind;
  std::string title;
  wpi::util::json settings;
  /// Only a Group from a file has them.
  std::optional<wpi::util::json> children;
  Cells size;
  Place at;
  bool optional = false;
};
}  // namespace detail

/**
 * A widget for a page, or a key for a Stream Deck. The functions below make the
 * usual ones, and this any other.
 */
class Widget {
 public:
  /**
   * Any widget of raptaboard's that shows a topic.
   *
   * @param kind its name in raptaboard, such as "SwerveDrive"
   * @param topic what it shows
   * @param options what's different from usual
   */
  Widget(std::string_view kind, const TopicPath& topic,
         const WidgetOptions& options = {});

  /**
   * Any widget of raptaboard's that shows no topic.
   *
   * @param kind its name in raptaboard, such as "Alerts"
   * @param options what's different from usual
   */
  explicit Widget(std::string_view kind, const WidgetOptions& options = {});

 private:
  friend struct detail::Access;
  explicit Widget(detail::WidgetData data) : m_data{std::move(data)} {}
  detail::WidgetData m_data;
};

/// One or more keys for a Stream Deck. Any widget is one.
class Keys {
 public:
  // NOLINTNEXTLINE(google-explicit-constructor)
  Keys(Widget key) : m_keys{std::move(key)} {}
  // NOLINTNEXTLINE(google-explicit-constructor)
  Keys(std::vector<Widget> keys) : m_keys{std::move(keys)} {}

 private:
  friend struct detail::Access;
  std::vector<Widget> m_keys;
};

/// What a line in a graph can have.
struct LineOptions {
  /// Such as "#FF8800".
  std::string color{};
};

/// A line in a graph: a topic, which can have a name of its own.
class Line {
 public:
  template <std::convertible_to<TopicPath> T>
  // NOLINTNEXTLINE(google-explicit-constructor)
  Line(const T& topic) : Line{TopicPath{topic}, ""} {}

  Line(const TopicPath& topic, std::string_view name,
       const LineOptions& options = {});

 private:
  friend struct detail::Access;
  std::string m_topic;
  std::string m_name;
  std::string m_color;
};

/// Words that stay the same.
Widget Label(std::string_view words, const WidgetOptions& options = {});

/// A topic's value as text, whatever its type.
Widget Text(const TopicPath& topic, const WidgetOptions& options = {});

/// A number, with so many decimals.
Widget Number(const TopicPath& topic, int decimals,
              const WidgetOptions& options = {});

/// A number with its unit, such as "V".
Widget Number(const TopicPath& topic, int decimals, std::string_view unit,
              const WidgetOptions& options = {});

/// A number in one unit, shown in another: Number("/a", 1, "rad", "deg").
Widget Number(const TopicPath& topic, int decimals, std::string_view unit,
              std::string_view showIn, const WidgetOptions& options = {});

/// A list or struct as a table, or everything below a table's path.
Widget Table(const TopicPath& topic, const WidgetOptions& options = {});

/// Green for true and red for false.
Widget Light(const TopicPath& topic, const WidgetOptions& options = {});

/// A switch that sets a boolean.
Widget ToggleSwitch(const TopicPath& topic, const WidgetOptions& options = {});

/// A button that sets a boolean, and shows it.
Widget ToggleButton(const TopicPath& topic, const WidgetOptions& options = {});

/// Sets a number, between low and high.
Widget Slider(const TopicPath& topic, double low, double high,
              const WidgetOptions& options = {});

/// A dial, from low to high.
Widget Gauge(const TopicPath& topic, double low, double high,
             const WidgetOptions& options = {});

/// A compass for a heading in degrees, counterclockwise as WPILib counts.
Widget Heading(const TopicPath& topic, const WidgetOptions& options = {});

/// A graph of one number.
Widget Graph(const TopicPath& topic, const WidgetOptions& options = {});

/// A graph of several: Graph({speed, Line("/a/setpoint", "Wanted")}).
Widget Graph(const std::vector<Line>& lines, const WidgetOptions& options = {});

/// A PID controller's gains, to change them.
Widget Pid(const TopicPath& table, const WidgetOptions& options = {});

/// A command from Tunables, with its button.
Widget Command(const TopicPath& table, const WidgetOptions& options = {});

/// A camera, by its name.
Widget Camera(std::string_view name, const WidgetOptions& options = {});

/// The field, with a robot pose on it.
Widget Field(const TopicPath& topic, const WidgetOptions& options = {});

// Stream Deck keys. A key only sets a value on the robot; robot code decides
// what to do with it.

/// One of the values of Choices.
struct Choice {
  /// On the key.
  std::string name;
  /// A number, text or a boolean.
  wpi::util::json value;
};

/// A key for each value, with the one that's set lit up:
/// Choices(SETPOINT, {{"Slow", 1000}, {"Fast", 4000}}).
Keys Choices(const TopicPath& topic, const std::vector<Choice>& values);

/// Sets a number, text or a boolean.
Widget SetKey(const TopicPath& topic, const wpi::util::json& value,
              std::string_view name, const WidgetOptions& options = {});

/// Adds to a number with each press. Less than 0 takes away.
Widget Step(const TopicPath& topic, double by,
            const WidgetOptions& options = {});

/// Adds to a number with each press, and stays between low and high.
Widget Step(const TopicPath& topic, double by, double low, double high,
            const WidgetOptions& options = {});

/// Turns a boolean on and off.
Widget ToggleKey(const TopicPath& topic, const WidgetOptions& options = {});

/// Makes a boolean true for as long as it's held.
Widget HoldKey(const TopicPath& topic, const WidgetOptions& options = {});

}  // namespace raptaboard
