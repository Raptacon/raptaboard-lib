#include <algorithm>
#include <cmath>
#include <format>
#include <string>
#include <string_view>
#include <vector>

#include "Internal.hpp"

namespace raptaboard::detail {

std::string NumberText(double value) {
  // Not "-nan", which some systems write.
  return std::isnan(value) ? "nan" : std::format("{:.6g}", value);
}

std::string AmountText(double value, std::string_view unit) {
  auto text = std::isnan(value) ? "nan" : std::format("{:.4g}", value);
  if (unit.empty()) {
    return text;
  }
  // "1.0 turns" reads right, "1 turns" doesn't.
  return std::format("{} {}", text == "1" ? "1.0" : text, unit);
}

std::string SecondsText(wpi::units::second_t value) {
  return std::format("{:.1f}", value.value());
}

static constexpr std::string_view SPACE = " \t\r\n\v\f";

std::string Strip(std::string_view text) {
  auto first = text.find_first_not_of(SPACE);
  if (first == std::string_view::npos) {
    return "";
  }
  return std::string{
      text.substr(first, text.find_last_not_of(SPACE) - first + 1)};
}

bool IsBlank(std::string_view text) {
  return text.find_first_not_of(SPACE) == std::string_view::npos;
}

size_t Length(std::string_view text) {
  // In UTF-8, every byte of a character but its first starts with 10.
  return std::ranges::count_if(text, [](char c) { return (c & 0xC0) != 0x80; });
}

std::string Join(const std::vector<std::string>& parts, std::string_view with) {
  std::string all;
  for (const auto& part : parts) {
    if (!all.empty()) {
      all += with;
    }
    all += part;
  }
  return all;
}

bool IsId(std::string_view id) {
  auto isPlain = [](char c) {
    return (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9');
  };
  return !id.empty() && id.size() <= 64 && isPlain(id.front()) &&
         std::ranges::all_of(id,
                             [&](char c) { return isPlain(c) || c == '-'; });
}

json Object() {
  json object;
  object.set_object();
  return object;
}

json List() {
  json list;
  list.set_array();
  return list;
}

void CheckJson(const json& value) {
  if (value.is_array()) {
    std::ranges::for_each(value.get_array(), CheckJson);
  } else if (value.is_object()) {
    for (const auto& [name, each] : value.get_object()) {
      CheckJson(each);
    }
  } else if (value.is_number() && !std::isfinite(value.get_number())) {
    throw std::invalid_argument(NumberText(value.get_number()) +
                                " isn't a number that can be sent");
  }
}

bool IsTrue(const json& object, std::string_view key) {
  auto found = object.is_object() ? object.lookup(key) : nullptr;
  return found && found->is_bool() && found->get_bool();
}

std::optional<std::string> TextIn(const json& object, std::string_view key) {
  auto found = object.is_object() ? object.lookup(key) : nullptr;
  return found && found->is_string() ? std::optional{found->get_string()}
                                     : std::nullopt;
}

}  // namespace raptaboard::detail
