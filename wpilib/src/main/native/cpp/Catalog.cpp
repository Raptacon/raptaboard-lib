#include <algorithm>
#include <format>
#include <map>
#include <set>
#include <string>
#include <string_view>
#include <vector>

#include "Internal.hpp"

namespace raptaboard::detail::catalog {

namespace {

struct Kind {
  bool needsTopic;
  std::set<std::string, std::less<>> settings;
  std::vector<std::string> types;
};

struct Catalog {
  std::vector<DeckModel> decks;
  std::map<std::string, Kind, std::less<>> kinds;

  Catalog() {
    auto all = json::parse_or_throw(TEXT);
    const auto& deck = all.at("deck");
    for (const auto& each : deck.at("models").get_array()) {
      decks.push_back({each.at("model").get_string(),
                       static_cast<int>(each.at("columns").get_number()),
                       static_cast<int>(each.at("rows").get_number())});
    }
    auto common = Strings(all.at("common_settings"));
    for (const auto& name : Strings(deck.at("settings"))) {
      common.push_back(name);
    }
    for (const auto& each : all.at("widgets").get_array()) {
      Kind kind{each.at("needs_topic").get_bool(),
                {common.begin(), common.end()},
                Strings(each.at("topic_types"))};
      for (const auto& name : Strings(each.at("settings"))) {
        kind.settings.insert(name);
      }
      for (const auto& name : Strings(each.at("also"))) {
        kinds.emplace(name, kind);
      }
      kinds.emplace(each.at("name").get_string(), kind);
    }
  }

  static std::vector<std::string> Strings(const json& list) {
    std::vector<std::string> strings;
    for (const auto& each : list.get_array()) {
      strings.push_back(each.get_string());
    }
    return strings;
  }
};

const Catalog& Get() {
  static const Catalog catalog;
  return catalog;
}

/// raptaboard may have other widgets from plugins, which aren't in the list.
bool IsPlugin(std::string_view kind) { return kind.starts_with("plugin:"); }

/// How many letters to change, add, drop or swap to get from one to the other.
size_t Distance(std::string_view a, std::string_view b) {
  std::vector<std::vector<size_t>> table(a.size() + 1,
                                         std::vector<size_t>(b.size() + 1));
  for (size_t i = 0; i <= a.size(); ++i) {
    for (size_t j = 0; j <= b.size(); ++j) {
      if (i == 0 || j == 0) {
        table[i][j] = i + j;
        continue;
      }
      table[i][j] = std::min({table[i - 1][j - 1] + (a[i - 1] != b[j - 1]),
                              table[i - 1][j] + 1, table[i][j - 1] + 1});
      if (i > 1 && j > 1 && a[i - 1] == b[j - 2] && a[i - 2] == b[j - 1]) {
        table[i][j] = std::min(table[i][j], table[i - 2][j - 2] + 1);
      }
    }
  }
  return table[a.size()][b.size()];
}

/// " Did you mean ...?" if one of the names is close, or nothing.
std::string DidYouMean(std::string_view name,
                       const std::set<std::string, std::less<>>& names) {
  std::string_view closest;
  size_t least = 0;
  for (const auto& each : names) {
    auto distance = Distance(name, each);
    if (distance * 5 <= 2 * std::max(name.size(), each.size()) &&
        (closest.empty() || distance < least)) {
      closest = each;
      least = distance;
    }
  }
  return closest.empty() ? "" : std::format(" Did you mean \"{}\"?", closest);
}

}  // namespace

const std::vector<DeckModel>& Decks() { return Get().decks; }

void CheckKind(std::string_view kind) {
  if (IsPlugin(kind) || Get().kinds.contains(kind)) {
    return;
  }
  std::set<std::string, std::less<>> names;
  for (const auto& [name, each] : Get().kinds) {
    names.insert(name);
  }
  throw PageError(std::format("raptaboard has no widget \"{}\".{}", kind,
                              DidYouMean(kind, names)));
}

bool NeedsTopic(std::string_view kind) {
  return IsPlugin(kind) || Get().kinds.find(kind)->second.needsTopic;
}

void CheckSetting(std::string_view kind, std::string_view name) {
  if (IsPlugin(kind)) {
    return;
  }
  const auto& settings = Get().kinds.find(kind)->second.settings;
  if (!settings.contains(name)) {
    throw PageError(std::format("{} has no setting \"{}\".{}", kind, name,
                                DidYouMean(name, settings)));
  }
}

void CheckDataType(std::string_view kind, std::string_view type) {
  if (IsPlugin(kind)) {
    return;
  }
  const auto& types = Get().kinds.find(kind)->second.types;
  auto has = [&](std::string_view each) {
    return std::ranges::find(types, each) != types.end();
  };
  if (!has(type) && !(type.starts_with("struct:") &&
                      has(type.ends_with("[]") ? "struct:*[]" : "struct:*"))) {
    throw PageError(std::format("{} can't show a {} topic, only: {}.", kind,
                                type,
                                types.empty() ? "a table" : Join(types, ", ")));
  }
}

}  // namespace raptaboard::detail::catalog
