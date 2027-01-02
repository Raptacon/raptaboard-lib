#include "raptaboard/Raptaboard.hpp"

#include <algorithm>
#include <exception>
#include <format>
#include <map>
#include <memory>
#include <set>
#include <stdexcept>
#include <string>
#include <string_view>
#include <utility>

#include <wpi/framework/RobotBase.hpp>
#include <wpi/nt/IntegerTopic.hpp>
#include <wpi/system/Errors.hpp>
#include <wpi/system/Timer.hpp>
#include <wpi/telemetry/Telemetry.hpp>

#include "Internal.hpp"

namespace raptaboard {

namespace detail {

std::string Words(std::exception_ptr error) {
  try {
    std::rethrow_exception(error);
  } catch (const std::exception& e) {
    return e.what();
  } catch (...) {
    return "it threw something that isn't a std::exception";
  }
}

void Failures::Tell(const std::string& about, const std::string& text) {
  auto there = m_alerts.find(about);
  if (there == m_alerts.end()) {
    wpi::util::Alert alert{text, wpi::util::Alert::Level::MEDIUM};
    alert.Set(true);
    m_alerts.emplace(about, std::move(alert));
  } else {
    there->second.SetText(text);
  }
  // One that comes and goes, such as a loose wire, would fill the Driver
  // Station.
  if (m_said.insert(about).second) {
    WPILIB_ReportError(wpi::err::Error, "raptaboard: {}", text);
  }
}

void Failures::Clear(const std::string& about) { m_alerts.erase(about); }

void Failures::Check(const MotorOwner& owner) const {
  if (auto failure = owner.Failure(); failure && m_strict) {
    std::rethrow_exception(failure);
  }
}

std::string Values::Add(std::string_view name,
                        std::function<void(std::string_view)> send,
                        const PublishOptions& options) {
  auto first = name.find_first_not_of('/');
  auto plain = first == name.npos
                   ? ""
                   : std::string{name.substr(
                         first, name.find_last_not_of('/') - first + 1)};
  if (plain.empty() || plain == "Telemetry" ||
      plain.starts_with("Telemetry/")) {
    throw PageError(
        std::format("Publish: \"{}\" has to be a name such as "
                    "\"Shooter/speed\". It goes under /Telemetry.",
                    name));
  }
  if (std::ranges::any_of(
          m_all, [&](const Sent& each) { return each.name == plain; })) {
    throw PageError(
        std::format("Publish: there is already a value named \"{}\".", name));
  }
  m_all.push_back({plain, std::move(send), options.unit});
  return "/Telemetry/" + plain;
}

void Values::Update() {
  for (auto& value : m_all) {
    auto about = "value " + value.name;
    try {
      value.send(value.name);
      if (!value.isUnitSent && !value.unit.empty()) {
        // It takes only JSON.
        wpi::telemetry::SetProperty(value.name, "unit",
                                    json{value.unit}.to_string());
        value.isUnitSent = true;
      }
      m_failures.Clear(about);
    } catch (...) {
      auto words = Words(std::current_exception());
      if (m_failures.IsStrict()) {
        std::throw_with_nested(std::runtime_error(
            std::format("The function given to Publish(\"{}\", ...) fails: {}",
                        value.name, words)));
      }
      // Tried again every loop, as a sensor can come back.
      m_failures.Tell(about,
                      std::format("Value \"{}\" fails: {}", value.name, words));
    }
  }
}

static std::string MenuId(std::string_view title) {
  constexpr size_t LONGEST = 24;
  std::string id;
  bool isGap = false;
  for (char c : title) {
    c = c >= 'A' && c <= 'Z' ? c - 'A' + 'a' : c;
    if ((c >= 'a' && c <= 'z') || (c >= '0' && c <= '9')) {
      if (isGap && !id.empty()) {
        id += '-';
      }
      id += c;
      isGap = false;
    } else {
      isGap = true;
    }
  }
  if (id.empty() || Length(title) > LONGEST) {
    throw PageError(
        std::format("Menu title \"{}\" must have a letter or number and at "
                    "most {} characters.",
                    title, LONGEST));
  }
  return id;
}

void MenuBar::Add(std::string_view title, const MenuItem& item) {
  constexpr size_t LONGEST_HINT = 200;
  auto id = MenuId(title);
  const auto& [hint, row, warn] = item.options;
  if (Length(hint) > LONGEST_HINT) {
    throw PageError(std::format("{}: the hint can have at most {} characters.",
                                title, LONGEST_HINT));
  }
  if (row < 1 || row > 3) {
    throw PageError(
        std::format("{}: there is no row {}, only 1, 2 and 3.", title, row));
  }
  int most = row == 3 ? 6 : 2;
  auto others = std::ranges::count_if(m_shown, [&](const auto& each) {
    return each.first != id && each.second.row == row;
  });
  if (others >= most) {
    throw PageError(
        std::format("{}: row {} is full, with {}. Remove one, or put it on a "
                    "page.",
                    title, row, most));
  }
  auto order = m_order.emplace(id, static_cast<int>(m_order.size()));
  auto details =
      json::object("id", id, "title", title, "kind", item.kind, "topic",
                   item.topic, "row", row, "order", order.first->second);
  if (!hint.empty()) {
    details["hint"] = hint;
  }
  if (warn) {
    details["warn"] = true;
  }
  auto text = details.to_string();
  auto there = m_shown.find(id);
  if (there == m_shown.end()) {
    there =
        m_shown
            .emplace(id, Shown{row, "",
                               m_nt.GetStringTopic("/raptaboard/Menus/" + id)
                                   .PublishEx("json", Object())})
            .first;
  }
  if (there->second.text != text) {
    there->second.topic.Set(text);
  }
  there->second.row = row;
  there->second.text = text;
}

void MenuBar::Remove(std::string_view title) { m_shown.erase(MenuId(title)); }

}  // namespace detail

using detail::Access;
using detail::json;

class Raptaboard::Impl {
 public:
  Impl(std::string_view code, wpi::nt::NetworkTableInstance nt,
       std::function<wpi::units::second_t()> clock, bool strict)
      : m_nt{nt},
        m_clock{std::move(clock)},
        m_failures{strict},
        m_values{m_failures},
        m_menus{nt},
        m_elastic{nt},
        m_pageMotors{m_failures},
        m_checklists{nt, code, m_failures,
                     [this](const Page& page) { Add(page); },
                     [this] { m_pageMotors.GiveWay(); }},
        m_deck{nt.GetStringTopic("/raptaboard/Deck/SelectedTab")
                   .Publish({.sendAll = true, .keepDuplicates = true})},
        m_format{nt.GetIntegerTopic("/raptaboard/Format").Publish()},
        m_library{nt.GetStringTopic("/raptaboard/Library").Publish()},
        m_openPage{nt.GetStringTopic("/raptaboard/OpenPage").Subscribe("")},
        m_pageState{nt.GetStringTopic("/raptaboard/PageControls")
                        .PublishEx("json", detail::Object())} {
    m_format.Set(FORMAT);
    // For raptaboard's problem reports.
    m_library.Set(std::format("raptaboardlib {} (C++)", detail::VERSION));
  }

  void Add(const Page& page) {
    if (Access::Data(page).placed.empty()) {
      throw PageError(page.Title() + ": add a widget before adding the page.");
    }
    auto there = m_pages.find(page.Id());
    if (there != m_pages.end() && there->second.page != page) {
      throw PageError(
          std::format("{}: there is already another page with the id \"{}\".",
                      page.Title(), page.Id()));
    }
    auto text = Access::Data(page).ToJson().to_string();
    if (there == m_pages.end()) {
      there = m_pages
                  .emplace(page.Id(),
                           Sent{page, m_nt.GetStringTopic("/raptaboard/Pages/" +
                                                          page.Id())
                                          .PublishEx("json", detail::Object())})
                  .first;
    }
    there->second.topic.Set(text);
    Access::Data(page).isAdded = true;
  }

  bool Has(const Page& page) const {
    auto there = m_pages.find(page.Id());
    return there != m_pages.end() && there->second.page == page;
  }

  void Remove(const Page& page) {
    if (Has(page)) {
      m_pages.erase(page.Id());
      Access::Data(page).isAdded = false;
    }
  }

  std::optional<Page> OpenPage() const {
    // Once raptaboard has gone, so has its topic.
    if (!m_openPage.GetTopic().Exists()) {
      return std::nullopt;
    }
    auto there = m_pages.find(m_openPage.Get());
    return there == m_pages.end() ? std::nullopt
                                  : std::optional{there->second.page};
  }

  void Update() {
    Part("Values", [this] { m_values.Update(); });
    // Before the pages, whose buttons give way to a checklist's step.
    Part("Checklists", [this] { m_checklists.Update(m_clock()); });
    Part("Page buttons", [this] { ShowPageState(m_clock()); });
  }

  wpi::nt::NetworkTableInstance m_nt;
  std::function<wpi::units::second_t()> m_clock;
  detail::Failures m_failures;
  detail::Values m_values;
  detail::MenuBar m_menus;
  detail::ElasticSender m_elastic;
  detail::PageMotors m_pageMotors;
  detail::ChecklistRunner m_checklists;
  wpi::nt::StringPublisher m_deck;

 private:
  /// The version of raptaboard's format that this library sends.
  static constexpr int FORMAT = 2;

  struct Sent {
    Page page;
    wpi::nt::StringPublisher topic;
  };

  /// Runs the open page's controls, and says which of its hints are in use.
  void ShowPageState(wpi::units::second_t now) {
    auto page = OpenPage();
    auto state = m_pageMotors.Look(page, now);
    if (page) {
      if (auto pressed = Access::Data(*page).HintsInUse(); !pressed.empty()) {
        state["page"] = page->Id();
        state["pressed"] = pressed;
      }
    }
    auto text = state.to_string();
    if (text != m_pageStateSent) {
      m_pageState.Set(text);
      m_pageStateSent = text;
    }
  }

  void Part(const std::string& name, const std::function<void()>& work) {
    if (m_stopped.contains(name)) {
      return;
    }
    try {
      work();
    } catch (...) {
      if (m_failures.IsStrict()) {
        throw;
      }
      // Not tried again until the code restarts, as motors would start and stop
      // with each try.
      m_stopped.insert(name);
      m_failures.Tell(
          "part " + name,
          std::format("{} stopped until the robot's code restarts: {}", name,
                      detail::Words(std::current_exception())));
      m_checklists.Release();
      m_pageMotors.Release();
    }
  }

  std::map<std::string, Sent, std::less<>> m_pages;
  std::set<std::string> m_stopped;
  // Kept, as a topic goes away with its publisher.
  wpi::nt::IntegerPublisher m_format;
  wpi::nt::StringPublisher m_library;
  wpi::nt::StringSubscriber m_openPage;
  wpi::nt::StringPublisher m_pageState;
  std::string m_pageStateSent;
};

Raptaboard::Raptaboard()
    : Raptaboard{detail::FindCode(wpi::RobotBase::IsReal())} {}

Raptaboard::Raptaboard(std::string_view code)
    : Raptaboard{code, wpi::nt::NetworkTableInstance::GetDefault(),
                 [] { return wpi::Timer::GetMonotonicTimestamp(); }} {}

Raptaboard::Raptaboard(std::string_view code, wpi::nt::NetworkTableInstance nt,
                       std::function<wpi::units::second_t()> clock)
    : m_impl{std::make_unique<Impl>(code, nt, std::move(clock),
                                    !wpi::RobotBase::IsReal())} {}

Raptaboard::Raptaboard(std::unique_ptr<Impl> impl) : m_impl{std::move(impl)} {}
Raptaboard::~Raptaboard() = default;
Raptaboard::Raptaboard(Raptaboard&&) noexcept = default;
Raptaboard& Raptaboard::operator=(Raptaboard&&) noexcept = default;

Raptaboard detail::Access::Make(std::string_view code,
                                wpi::nt::NetworkTableInstance nt,
                                std::function<wpi::units::second_t()> clock,
                                bool strict) {
  return Raptaboard{
      std::make_unique<Raptaboard::Impl>(code, nt, std::move(clock), strict)};
}

void Raptaboard::Add(const Page& page) { m_impl->Add(page); }

void Raptaboard::Add(const Checklist& checklist) {
  m_impl->m_checklists.Add(checklist);
}

void Raptaboard::Remove(const Page& page) { m_impl->Remove(page); }

Value Raptaboard::AddValue(std::string_view name,
                           std::function<void(std::string_view)> send,
                           const PublishOptions& options) {
  return Value{m_impl->m_values.Add(name, std::move(send), options)};
}

void Raptaboard::Menu(std::string_view title, const MenuItem& item) {
  m_impl->m_menus.Add(title, item);
}

void Raptaboard::RemoveMenu(std::string_view title) {
  m_impl->m_menus.Remove(title);
}

void Raptaboard::SelectTab(const Page& page) {
  if (!m_impl->Has(page)) {
    throw PageError(page.Title() + ": add the page before selecting it.");
  }
  // By its topic, as a tab in someone's layout can have the page's title.
  SelectTab("/raptaboard/Pages/" + page.Id());
}

void Raptaboard::SelectTab(std::string_view tab) {
  m_impl->m_elastic.SelectTab(tab);
}

void Raptaboard::SelectTab(int tab) { SelectTab(std::to_string(tab)); }

void Raptaboard::SelectDeckTab(std::string_view tab) {
  m_impl->m_deck.Set(tab);
}

void Raptaboard::SendNotification(const Notification& notification) {
  m_impl->m_elastic.SendNotification(notification);
}

void Raptaboard::Offer(const Checklist& checklist) {
  m_impl->m_checklists.Offer(checklist);
}

std::optional<Page> Raptaboard::OpenPage() const { return m_impl->OpenPage(); }

const json& Raptaboard::Run() const { return m_impl->m_checklists.Run(); }

void Raptaboard::Update() { m_impl->Update(); }

}  // namespace raptaboard
