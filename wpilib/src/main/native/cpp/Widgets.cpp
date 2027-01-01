#include "raptaboard/Widgets.hpp"

#include <algorithm>
#include <cmath>
#include <format>
#include <limits>
#include <map>
#include <ranges>
#include <stdexcept>
#include <string>
#include <string_view>
#include <vector>

#include "Internal.hpp"

namespace raptaboard {

using detail::Access;
using detail::json;
using detail::NumberText;
using detail::Put;

namespace detail {

json Color(const json& value) {
  if (!value.is_string()) {
    return value;
  }
  const auto& text = value.get_string();
  if (text.size() != 7 || text[0] != '#' ||
      text.find_first_not_of("0123456789abcdefABCDEF", 1) != text.npos) {
    return value;
  }
  return 0xFF000000LL | std::stoll(text.substr(1), nullptr, 16);
}

void Put(Widget& widget, std::string_view name, const json& value) {
  auto& data = Access::Data(widget);
  try {
    CheckJson(value);
  } catch (const std::invalid_argument& e) {
    throw PageError(
        std::format("{}, setting {}: {}.", data.kind, name, e.what()));
  }
  data.settings[name] = name.ends_with("color") ? Color(value) : value;
}

Size PageSize(const WidgetData& widget) {
  // As large as raptaboard makes a new one, or a little smaller.
  static const std::map<std::string, Size, std::less<>> USUAL{
      {"Graph", {4, 3}},          {"Radial Gauge", {2, 2}},
      {"Number Slider", {3, 1}},  {"PIDController", {4, 2}},
      {"Command", {2, 1}},        {"Camera Stream", {4, 3}},
      {"Field", {6, 3}},          {"Alerts", {4, 2}},
      {"Driver Station", {3, 2}}, {"SwerveDrive", {3, 3}},
      {"Mechanism2d", {3, 3}},    {"Table", {4, 2}},
      {"Text Display", {2, 1}},   {"Label", {2, 1}}};
  if (!std::isnan(widget.size.columns)) {
    return {widget.size.columns, widget.size.rows};
  }
  auto found = USUAL.find(widget.kind);
  return found == USUAL.end() ? Size{1, 1} : found->second;
}

Size KeySize(const WidgetData& widget) {
  return std::isnan(widget.size.columns)
             ? Size{1, 1}
             : Size{widget.size.columns, widget.size.rows};
}

}  // namespace detail

namespace {

const std::string& CheckTopic(const TopicPath& topic) {
  const auto& path = topic.Path();
  if (!path.starts_with("/") ||
      path.find_first_not_of('/') == std::string::npos) {
    throw PageError(
        std::format("Topic \"{}\" must be a full path, such as "
                    "\"/Telemetry/Flywheel/rpm\".",
                    path));
  }
  return path;
}

std::string TitleOf(const std::string& topic) {
  std::vector<std::string> parts;
  for (auto&& part : std::views::split(topic, '/')) {
    if (!part.empty()) {
      parts.emplace_back(part.begin(), part.end());
    }
  }
  // A chooser's pick is one step down, in "tune" or "value".
  if (parts.size() > 1 && (parts.back() == "tune" || parts.back() == "value")) {
    parts.pop_back();
  }
  return parts.back();
}

/// With what was asked for, after the widget's own usual settings.
Widget With(Widget widget, const WidgetOptions& options) {
  auto& data = Access::Data(widget);
  if (options.title) {
    data.title = *options.title;
  }
  const auto& [columns, rows] = options.size;
  if (!(std::isnan(columns) && std::isnan(rows))) {
    if (!(columns > 0 && rows > 0)) {
      throw PageError(
          std::format("{}: size {} by {} must be more than 0 each way.",
                      data.kind, NumberText(columns), NumberText(rows)));
    }
    data.size = options.size;
  }
  const auto& [column, row] = options.at;
  if (!(std::isnan(column) && std::isnan(row))) {
    if (!(column >= 0 && row >= 0)) {
      throw PageError(std::format("{}: at {}, {} can't be less than 0.",
                                  data.kind, NumberText(column),
                                  NumberText(row)));
    }
    data.at = options.at;
  }
  if (!options.dataType.empty()) {
    detail::catalog::CheckDataType(data.kind, options.dataType);
    Put(widget, "data_type", options.dataType);
  }
  for (const auto& [name, value] : options.settings) {
    detail::catalog::CheckSetting(data.kind, name);
    Put(widget, name, value);
  }
  data.optional = options.optional;
  return widget;
}

Widget Of(std::string_view kind, const TopicPath& topic,
          std::string_view type) {
  Widget widget{kind, topic};
  Put(widget, "data_type", type);
  return widget;
}

Widget Ranged(std::string_view kind, const TopicPath& topic, double low,
              double high, const WidgetOptions& options) {
  if (!(low < high)) {
    throw PageError(
        std::format("{}: the low end ({}) must be less than the high end ({}).",
                    kind, NumberText(low), NumberText(high)));
  }
  auto widget = Of(kind, topic, "double");
  Put(widget, "min_value", low);
  Put(widget, "max_value", high);
  return With(std::move(widget), options);
}

/// Makes it a key that does something when it's pressed.
Widget Action(Widget key, std::string_view kind, const TopicPath& topic,
              json details, const WidgetOptions& options) {
  details["kind"] = kind;
  details["topic"] = CheckTopic(topic);
  Put(key, "deck_action", details);
  return With(std::move(key), options);
}

json KeyValue(const json& value) {
  if (!value.is_number() && !value.is_bool() && !value.is_string()) {
    throw PageError(
        std::format("A key writes a number, text or a boolean, not {}.",
                    value.to_string()));
  }
  return json::object("value", value);
}

}  // namespace

Widget::Widget(std::string_view kind, const TopicPath& topic,
               const WidgetOptions& options) {
  detail::catalog::CheckKind(kind);
  if (!detail::catalog::NeedsTopic(kind)) {
    throw PageError(std::format("{} doesn't show a topic.", kind));
  }
  m_data = {std::string{kind},
            TitleOf(CheckTopic(topic)),
            detail::Object(),
            std::nullopt,
            {},
            {}};
  Put(*this, "topic", topic.Path());
  Put(*this, "period", 0.06);
  *this = With(std::move(*this), options);
}

Widget::Widget(std::string_view kind, const WidgetOptions& options) {
  detail::catalog::CheckKind(kind);
  if (detail::catalog::NeedsTopic(kind)) {
    throw PageError(std::format("{} needs a topic.", kind));
  }
  m_data = {std::string{kind},
            std::string{kind},
            detail::Object(),
            std::nullopt,
            {},
            {}};
  *this = With(std::move(*this), options);
}

Line::Line(const TopicPath& topic, std::string_view name,
           const LineOptions& options)
    : m_topic{CheckTopic(topic)}, m_name{name}, m_color{options.color} {}

Widget Label(std::string_view words, const WidgetOptions& options) {
  Widget label{"Label"};
  Access::Data(label).title = words;
  return With(std::move(label), options);
}

Widget Text(const TopicPath& topic, const WidgetOptions& options) {
  return Widget{"Text Display", topic, options};
}

static Widget PlainNumber(const TopicPath& topic, int decimals) {
  auto number = Of("Text Display", topic, "double");
  Put(number, "decimal_places", decimals);
  return number;
}

static Widget NumberIn(const TopicPath& topic, int decimals,
                       std::string_view unit) {
  auto number = PlainNumber(topic, decimals);
  Put(number, "unit", unit);
  Put(number, "show_unit", true);
  return number;
}

Widget Number(const TopicPath& topic, int decimals,
              const WidgetOptions& options) {
  return With(PlainNumber(topic, decimals), options);
}

Widget Number(const TopicPath& topic, int decimals, std::string_view unit,
              const WidgetOptions& options) {
  return With(NumberIn(topic, decimals, unit), options);
}

Widget Number(const TopicPath& topic, int decimals, std::string_view unit,
              std::string_view showIn, const WidgetOptions& options) {
  auto number = NumberIn(topic, decimals, unit);
  Put(number, "convert", json::object("from", unit, "to", showIn));
  return With(std::move(number), options);
}

Widget Table(const TopicPath& topic, const WidgetOptions& options) {
  return With(Of("Table", topic, "string"), options);
}

Widget Light(const TopicPath& topic, const WidgetOptions& options) {
  return With(Of("Boolean Box", topic, "boolean"), options);
}

Widget ToggleSwitch(const TopicPath& topic, const WidgetOptions& options) {
  return With(Of("Toggle Switch", topic, "boolean"), options);
}

Widget ToggleButton(const TopicPath& topic, const WidgetOptions& options) {
  return With(Of("Toggle Button", topic, "boolean"), options);
}

Widget Slider(const TopicPath& topic, double low, double high,
              const WidgetOptions& options) {
  return Ranged("Number Slider", topic, low, high, options);
}

Widget Gauge(const TopicPath& topic, double low, double high,
             const WidgetOptions& options) {
  return Ranged("Radial Gauge", topic, low, high, options);
}

Widget Heading(const TopicPath& topic, const WidgetOptions& options) {
  auto heading = Of("Gyro", topic, "double");
  Put(heading, "counter_clockwise_positive", true);
  return With(std::move(heading), options);
}

Widget Graph(const TopicPath& topic, const WidgetOptions& options) {
  return With(Of("Graph", topic, "double"), options);
}

Widget Graph(const std::vector<Line>& lines, const WidgetOptions& options) {
  if (lines.empty()) {
    throw PageError("Graph needs at least one line.");
  }
  // The first is the graph's own topic, and the others are added to it.
  auto graph = Of("Graph", Access::Topic(lines[0]), "double");
  auto series = detail::List();
  for (const auto& line : lines | std::views::drop(1)) {
    auto shown =
        json::object("topic", Access::Topic(line), "data_type", "double");
    if (!Access::Name(line).empty()) {
      shown["name"] = Access::Name(line);
    }
    if (!Access::Color(line).empty()) {
      shown["color"] = detail::Color(Access::Color(line));
    }
    series.emplace_back(std::move(shown));
  }
  if (!series.empty()) {
    Put(graph, "series", series);
  }
  return With(std::move(graph), options);
}

Widget Pid(const TopicPath& table, const WidgetOptions& options) {
  Widget pid{"PIDController", table};
  Put(pid, "allow_control", false);
  return With(std::move(pid), options);
}

Widget Command(const TopicPath& table, const WidgetOptions& options) {
  Widget command{"Command", table};
  Put(command, "allow_control", false);
  return With(std::move(command), options);
}

Widget Camera(std::string_view name, const WidgetOptions& options) {
  return Widget{"Camera Stream", std::format("/CameraPublisher/{}", name),
                options};
}

Widget Field(const TopicPath& topic, const WidgetOptions& options) {
  return Widget{"Field", topic, options};
}

Keys Choices(const TopicPath& topic, const std::vector<Choice>& values) {
  if (values.empty()) {
    throw PageError("Choices needs at least one value.");
  }
  std::vector<Widget> keys;
  for (const auto& [name, value] : values) {
    keys.push_back(Action(Label(name), "radio", topic, KeyValue(value), {}));
  }
  return keys;
}

Widget SetKey(const TopicPath& topic, const json& value, std::string_view name,
              const WidgetOptions& options) {
  return Action(Label(name), "set", topic, KeyValue(value), options);
}

Widget Step(const TopicPath& topic, double by, const WidgetOptions& options) {
  constexpr auto ANY = std::numeric_limits<double>::infinity();
  return Step(topic, by, -ANY, ANY, options);
}

Widget Step(const TopicPath& topic, double by, double low, double high,
            const WidgetOptions& options) {
  if (by == 0) {
    throw PageError(
        "Step: a press must change the value, so \"by\" can't be 0.");
  }
  auto details = json::object("by", by);
  if (!std::isinf(low)) {
    details["min"] = low;
  }
  if (!std::isinf(high)) {
    details["max"] = high;
  }
  return Action(Label((by > 0 ? "+" : "") + NumberText(by)), "step", topic,
                std::move(details), options);
}

Widget ToggleKey(const TopicPath& topic, const WidgetOptions& options) {
  return Action(Light(topic), "toggle", topic, detail::Object(), options);
}

Widget HoldKey(const TopicPath& topic, const WidgetOptions& options) {
  return Action(Light(topic), "momentary", topic, detail::Object(), options);
}

MenuItem Chooser(const TopicPath& topic, const MenuOptions& options) {
  auto path = CheckTopic(topic);
  path.erase(path.find_last_not_of('/') + 1);
  return {"choices", path, options};
}

MenuItem Checkbox(const TopicPath& topic, const MenuOptions& options) {
  return {"checkbox", CheckTopic(topic), options};
}

MenuItem Info(const TopicPath& topic, const MenuOptions& options) {
  return {"info", CheckTopic(topic), options};
}

}  // namespace raptaboard
