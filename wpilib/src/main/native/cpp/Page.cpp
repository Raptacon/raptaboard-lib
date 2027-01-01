#include "raptaboard/Page.hpp"

#include <algorithm>
#include <cmath>
#include <filesystem>
#include <format>
#include <fstream>
#include <iterator>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "Internal.hpp"

namespace raptaboard {

using detail::Access;
using detail::json;
using detail::NumberText;
using detail::Placed;
using detail::Size;

namespace {

/// The size of a cell in a page, in pixels.
constexpr double CELL = 128.0;
/// A stick or trigger moved less than this isn't in use.
constexpr double USED_FROM = 0.2;
constexpr int LAST_PORT = 5;

bool Overlaps(const Place& at, const Size& size, const Place& other,
              const Size& otherSize) {
  // A tiny gap is allowed for, as opened files can have fractions of a cell.
  return at.column + size.columns > other.column + 1e-6 &&
         other.column + otherSize.columns > at.column + 1e-6 &&
         at.row + size.rows > other.row + 1e-6 &&
         other.row + otherSize.rows > at.row + 1e-6;
}

bool IsSet(const Place& at) { return !std::isnan(at.column); }

std::string PlaceText(const Place& at) {
  return std::format("[{}, {}]", NumberText(at.column), NumberText(at.row));
}

void Put(detail::PageData& page, const Widget& widget, const Place& at) {
  const auto& data = Access::Data(widget);
  for (const auto& other : page.placed) {
    const auto& there = Access::Data(other.widget);
    if (Overlaps(at, PageSize(data), other.at, PageSize(there))) {
      throw PageError(std::format(
          "{}: \"{}\" at {} is on top of \"{}\" at {}. Move one, or make it "
          "smaller.",
          page.title, data.title, PlaceText(at), there.title,
          PlaceText(other.at)));
    }
  }
  page.placed.push_back({widget, at});
}

/// Finds a place for every key, or gives nothing if they don't fit.
std::optional<std::vector<Placed>> Fit(const std::vector<Widget>& keys,
                                       const detail::catalog::DeckModel& deck) {
  std::vector<Placed> placed;
  auto isFree = [&](const Place& at, const Size& size) {
    return at.column + size.columns <= deck.columns &&
           at.row + size.rows <= deck.rows &&
           std::ranges::none_of(placed, [&](const Placed& other) {
             return Overlaps(at, size, other.at,
                             KeySize(Access::Data(other.widget)));
           });
  };
  // Keys placed by hand first, so the others go round them.
  for (bool byHand : {true, false}) {
    for (const auto& key : keys) {
      const auto& data = Access::Data(key);
      if (IsSet(data.at) != byHand) {
        continue;
      }
      std::vector<Place> places;
      if (byHand) {
        places.push_back(data.at);
      } else {
        for (int row = 0; row < deck.rows; ++row) {
          for (int column = 0; column < deck.columns; ++column) {
            places.push_back(
                {static_cast<double>(column), static_cast<double>(row)});
          }
        }
      }
      auto free = std::ranges::find_if(
          places, [&](const Place& at) { return isFree(at, KeySize(data)); });
      if (free == places.end()) {
        return std::nullopt;
      }
      placed.push_back({key, *free});
    }
  }
  return placed;
}

void Arrange(detail::PageData& page,
             const std::vector<detail::catalog::DeckModel>& models,
             const std::vector<Keys>& keys) {
  std::vector<Widget> every;
  for (const auto& each : keys) {
    std::ranges::copy(Access::All(each), std::back_inserter(every));
  }
  if (every.empty()) {
    throw PageError(page.title + ": a deck needs at least one key.");
  }
  std::vector<std::pair<std::string, std::vector<Placed>>> arranged;
  for (const auto& deck : models) {
    auto left = every;
    auto placed = Fit(left, deck);
    while (!placed) {
      // The last one that can be missed goes first.
      auto last = std::find_if(left.rbegin(), left.rend(), [](const Widget& w) {
        return Access::Data(w).optional;
      });
      if (last == left.rend()) {
        throw PageError(std::format(
            "{}: the keys don't fit on the {} Stream Deck ({} by {} keys). "
            "Make some optional, or use DeckFor for the models you have.",
            page.title, deck.name, deck.columns, deck.rows));
      }
      left.erase(std::next(last).base());
      placed = Fit(left, deck);
    }
    arranged.emplace_back(deck.name, std::move(*placed));
  }
  for (auto& [model, placed] : arranged) {
    auto there = std::ranges::find(page.decks, model,
                                   [](const auto& deck) { return deck.first; });
    if (there == page.decks.end()) {
      page.decks.emplace_back(model, std::move(placed));
    } else {
      there->second = std::move(placed);
    }
  }
}

json Tab(const std::string& name, const std::vector<Placed>& placed,
         bool isDeck) {
  auto layouts = detail::List();
  auto containers = detail::List();
  for (const auto& [widget, at] : placed) {
    const auto& data = Access::Data(widget);
    auto size = isDeck ? KeySize(data) : PageSize(data);
    auto container = json::object(
        "title", data.title, "x", at.column * CELL, "y", at.row * CELL, "width",
        size.columns * CELL, "height", size.rows * CELL, "type", data.kind,
        "properties", data.settings);
    if (data.children) {
      container["children"] = *data.children;
      layouts.emplace_back(std::move(container));
    } else {
      containers.emplace_back(std::move(container));
    }
  }
  return json::object(
      "name", name, "grid_layout",
      json::object("layouts", layouts, "containers", containers));
}

json DeckTabs(const detail::PageData& page) {
  auto tabs = detail::List();
  for (const auto& [model, keys] : page.decks) {
    auto tab = Tab(std::format("Deck: {} ({})", page.title, model), keys, true);
    tab["deck"] = json::object("model", model);
    tabs.emplace_back(std::move(tab));
  }
  return tabs;
}

/// Reads a widget of a file. Its errors are the JSON library's own.
Placed FromContainer(const json& from, double cell, bool isLayout) {
  detail::WidgetData data;
  data.kind = from.at("type").get_string();
  data.title = from.at("title").get_string();
  auto settings = from.lookup("properties");
  data.settings = settings ? *settings : detail::Object();
  if (isLayout) {
    auto children = from.lookup("children");
    data.children = children ? *children : detail::List();
  }
  data.size = {from.at("width").get_number() / cell,
               from.at("height").get_number() / cell};
  return {Access::Make(std::move(data)),
          {from.at("x").get_number() / cell, from.at("y").get_number() / cell}};
}

/// What a button or stick is called, and what it usually does.
struct ControlPlace {
  std::string_view place;
  std::string_view label;
  std::string_view usual;
};

ControlPlace PlaceOf(Button button) {
  switch (button) {
    case Button::FACE_DOWN:
      return {"face_down", "A", "press"};
    case Button::FACE_RIGHT:
      return {"face_right", "B", "press"};
    case Button::FACE_LEFT:
      return {"face_left", "X", "press"};
    case Button::FACE_UP:
      return {"face_up", "Y", "press"};
    case Button::LEFT_BUMPER:
      return {"left_bumper", "Left bumper", "press"};
    case Button::RIGHT_BUMPER:
      return {"right_bumper", "Right bumper", "press"};
    case Button::BACK:
      return {"back", "Back", "press"};
    case Button::START:
      return {"start", "Start", "press"};
    case Button::LEFT_STICK:
      return {"left_stick", "Left stick", "press"};
    case Button::RIGHT_STICK:
      return {"right_stick", "Right stick", "press"};
    case Button::DPAD_UP:
      return {"dpad_up", "D-pad up", "press"};
    case Button::DPAD_DOWN:
      return {"dpad_down", "D-pad down", "press"};
    case Button::DPAD_LEFT:
      return {"dpad_left", "D-pad left", "press"};
    case Button::DPAD_RIGHT:
      return {"dpad_right", "D-pad right", "press"};
    default:
      throw PageError(
          std::format("raptaboard can't show the button with number {}.",
                      static_cast<int>(button)));
  }
}

ControlPlace PlaceOf(Axis axis) {
  switch (axis) {
    case Axis::LEFT_X:
    case Axis::LEFT_Y:
      return {"left_stick_move", "Left stick", "move"};
    case Axis::RIGHT_X:
    case Axis::RIGHT_Y:
      return {"right_stick_move", "Right stick", "move"};
    case Axis::LEFT_TRIGGER:
      return {"left_trigger", "Left trigger", "hold"};
    case Axis::RIGHT_TRIGGER:
      return {"right_trigger", "Right trigger", "hold"};
  }
  throw PageError(std::format("raptaboard can't show the axis with number {}.",
                              static_cast<int>(axis)));
}

bool IsInUse(const wpi::Gamepad& pad, Axis axis) {
  switch (axis) {
    case Axis::LEFT_X:
    case Axis::LEFT_Y:
      return std::hypot(pad.GetLeftX(), pad.GetLeftY()) > USED_FROM;
    case Axis::RIGHT_X:
    case Axis::RIGHT_Y:
      return std::hypot(pad.GetRightX(), pad.GetRightY()) > USED_FROM;
    case Axis::LEFT_TRIGGER:
      return pad.GetLeftTrigger() > USED_FROM;
    case Axis::RIGHT_TRIGGER:
      return pad.GetRightTrigger() > USED_FROM;
  }
  return false;
}

std::string_view HowText(How how) {
  switch (how) {
    case How::PRESS:
      return "press";
    case How::HOLD:
      return "hold";
    case How::TOGGLE:
      return "toggle";
    case How::MOVE:
      return "move";
  }
  return "press";
}

void AddHint(detail::PageData& page, std::string_view title,
             const ControlPlace& place, int port, const HintOptions& options,
             std::function<bool(const wpi::Gamepad&)> isUsed) {
  if (detail::IsBlank(title)) {
    throw PageError("A hint needs a title.");
  }
  auto controller = json::object(
      "button", place.place, "label",
      detail::Strip(options.label.value_or(std::string{place.label})), "port",
      port);
  if (!detail::IsBlank(options.name)) {
    controller["name"] = detail::Strip(options.name);
  }
  auto shown =
      json::object("title", detail::Strip(title), "hint", true, "control",
                   options.how ? HowText(*options.how) : place.usual,
                   "controller", controller);
  auto pad = std::make_shared<wpi::Gamepad>(port);
  page.hints.push_back({std::move(shown), [pad, isUsed = std::move(isUsed)] {
                          return pad->IsConnected() && isUsed(*pad);
                        }});
}

}  // namespace

Controller::Controller(int port) : m_port{port} {
  if (port < 0 || port > LAST_PORT) {
    throw PageError(std::format("Controllers are numbered 0 to {}, not {}.",
                                LAST_PORT, port));
  }
}

Page::Page(std::string_view id, std::string_view title)
    : m_data{std::make_shared<detail::PageData>()} {
  if (!detail::IsId(id)) {
    throw PageError(
        std::format("Page id \"{}\" can only have small letters, digits and "
                    "\"-\" (64 at most).",
                    id));
  }
  if (detail::IsBlank(title)) {
    throw PageError("A page needs a title.");
  }
  m_data->id = id;
  m_data->title = title;
}

Page Page::FromFile(const std::filesystem::path& path, std::string_view id,
                    std::string_view tab) {
  std::ifstream file{path, std::ios::binary};
  if (!file) {
    throw PageError(std::format("Can't read {}.", path.string()));
  }
  std::string text{std::istreambuf_iterator<char>{file}, {}};
  auto wrong = [&](std::string_view why) {
    return PageError(std::format("{} isn't a raptaboard layout file: {}.",
                                 path.string(), why));
  };
  auto layout = json::parse(text);
  if (!layout || !layout->is_object()) {
    throw wrong("it isn't JSON with an object");
  }

  std::vector<std::string> names;
  const json* found = nullptr;
  try {
    for (const auto& each : layout->at("tabs").get_array()) {
      if (each.contains("deck")) {
        continue;
      }
      names.push_back(each.at("name").get_string());
      if (names.back() == tab || (tab.empty() && names.size() == 1)) {
        found = &each;
      }
    }
  } catch (const std::exception& e) {
    throw wrong(e.what());
  }
  if (!found || (tab.empty() && names.size() > 1)) {
    throw PageError(std::format("{}: choose a tab, one of: {}.", path.string(),
                                detail::Join(names, ", ")));
  }

  Page page{id, found->at("name").get_string()};
  try {
    auto grid = layout->lookup("grid_size");
    double cell = grid ? grid->get_number() : CELL;
    if (auto scale = found->lookup("scale")) {
      page.m_data->scale = *scale;
    }
    // Not checked for overlaps: raptaboard lets people put one partly over
    // another on purpose.
    const auto& all = found->at("grid_layout");
    if (auto layouts = all.lookup("layouts")) {
      for (const auto& each : layouts->get_array()) {
        page.m_data->placed.push_back(FromContainer(each, cell, true));
      }
    }
    for (const auto& each : all.at("containers").get_array()) {
      page.m_data->placed.push_back(FromContainer(each, cell, false));
    }
  } catch (const std::exception& e) {
    throw wrong(e.what());
  }
  return page;
}

const std::string& Page::Id() const { return m_data->id; }

const std::string& Page::Title() const { return m_data->title; }

void Page::Row(const std::vector<Widget>& widgets) {
  double top = 0;
  for (const auto& [widget, at] : m_data->placed) {
    top = std::max(top, at.row + PageSize(Access::Data(widget)).rows);
  }
  double column = 0;
  for (const auto& widget : widgets) {
    const auto& data = Access::Data(widget);
    if (IsSet(data.at)) {
      Put(*m_data, widget, data.at);
    } else {
      Put(*m_data, widget, {column, top});
      column += PageSize(data).columns;
    }
  }
}

void Page::Deck(const std::vector<Keys>& keys) {
  Arrange(*m_data, detail::catalog::Decks(), keys);
}

void Page::DeckFor(std::string_view model, const std::vector<Keys>& keys) {
  std::vector<std::string> names;
  for (const auto& deck : detail::catalog::Decks()) {
    if (deck.name == model) {
      Arrange(*m_data, {deck}, keys);
      return;
    }
    names.push_back(deck.name);
  }
  throw PageError(std::format("There is no Stream Deck model \"{}\", only: {}.",
                              model, detail::Join(names, ", ")));
}

void Page::Hint(std::string_view title, Button button,
                const Controller& controller, const HintOptions& options) {
  AddHint(*m_data, title, PlaceOf(button), controller.Port(), options,
          [button](const wpi::Gamepad& pad) { return pad.GetButton(button); });
}

void Page::Hint(std::string_view title, Axis axis, const Controller& controller,
                const HintOptions& options) {
  AddHint(*m_data, title, PlaceOf(axis), controller.Port(), options,
          [axis](const wpi::Gamepad& pad) { return IsInUse(pad, axis); });
}

void Page::Save(const std::filesystem::path& path) const {
  auto tabs = json::array(m_data->Tab());
  // By name, as GCC doesn't keep a nameless one until the loop's end.
  auto decks = DeckTabs(*m_data);
  for (const auto& deck : decks.get_array()) {
    tabs.emplace_back(json{deck});
  }
  std::ofstream file{path, std::ios::binary};
  file << json::object("version", 1.0, "grid_size", static_cast<int>(CELL),
                       "tabs", tabs)
              .to_string()
       << "\n";
  file.close();
  if (!file) {
    throw PageError(std::format("Can't write {}.", path.string()));
  }
}

namespace detail {

json PageData::Tab() const {
  auto tab = raptaboard::Tab(title, placed, false);
  if (scale) {
    tab["scale"] = *scale;
  }
  return tab;
}

json PageData::Containers() const {
  return Tab().at("grid_layout").at("containers");
}

json PageData::HintsInUse() const {
  auto used = List();
  for (size_t i = 0; i < hints.size(); ++i) {
    if (hints[i].isInUse()) {
      used.emplace_back(i);
    }
  }
  return used;
}

json PageData::ToJson() const {
  auto page = json::object("id", id, "title", title, "tab", Tab());
  if (!decks.empty()) {
    page["decks"] = DeckTabs(*this);
  }
  if (!hints.empty()) {
    auto controls = List();
    for (const auto& hint : hints) {
      controls.emplace_back(json{hint.shown});
    }
    page["controls"] = controls;
  }
  return page;
}

}  // namespace detail

}  // namespace raptaboard
