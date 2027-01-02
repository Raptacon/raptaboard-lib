#include "raptaboard/Checklist.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <format>
#include <map>
#include <memory>
#include <stdexcept>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "Internal.hpp"

namespace raptaboard {

using detail::Access;
using detail::ChecklistData;
using detail::IsBlank;
using detail::json;
using detail::NumberText;
using detail::StepData;

namespace {

constexpr size_t MOST_VERSION = 40;
constexpr size_t MOST_REASON = 80;
/// How many cells a step's widgets can take, each way.
constexpr int MOST_CELLS = 24;
constexpr wpi::units::second_t MOST_LIMIT{600};
/// How much a step's graph shows, and keeps, in seconds.
constexpr double GRAPH_SHOWS = 30;
constexpr double GRAPH_KEEPS = 300;

constexpr std::array<std::string_view, 6> SKIP_REASONS{
    "Not testable in current location",
    "Not enough time",
    "Checked by hand",
    "Part isn't installed",
    "Waiting for a repair",
    "Doesn't apply today"};

std::string Where(const ChecklistData& list, const StepData& step) {
  return std::format("{}, step \"{}\"", list.title, step.id);
}

template <typename T>
void AddNew(std::vector<T>& all, const T& each) {
  if (std::ranges::find(all, each) == all.end()) {
    all.push_back(each);
  }
}

/// A step's or list's own reasons, and then the others, each once.
std::vector<std::string> Reasons(const std::string& where,
                                 const std::vector<std::string>& own,
                                 const std::vector<std::string>& after) {
  std::vector<std::string> reasons;
  for (const auto* some : {&own, &after}) {
    for (const auto& reason : *some) {
      if (IsBlank(reason) || detail::Length(reason) > MOST_REASON) {
        throw ChecklistError(std::format(
            "{}: a skip reason needs 1 to {} characters, not \"{}\".", where,
            MOST_REASON, reason));
      }
      AddNew(reasons, reason);
    }
  }
  return reasons;
}

std::vector<std::string> ListReasons(const ChecklistData& list) {
  return Reasons(list.title, list.options.skipReasons,
                 {SKIP_REASONS.begin(), SKIP_REASONS.end()});
}

std::string_view WhenText(When when) {
  switch (when) {
    case When::MATCH:
      return "match";
    case When::DAY:
      return "day";
    case When::REPAIR:
      return "repair";
    case When::ANY:
      return "any";
  }
  return "any";
}

std::shared_ptr<StepData> AddStep(ChecklistData& list, std::string_view id,
                                  std::string_view title, std::string_view kind,
                                  const ConfirmOptions& common) {
  if (!detail::IsId(id)) {
    throw ChecklistError(
        std::format("Step id \"{}\" can only have small letters, digits and "
                    "\"-\" (64 at most).",
                    id));
  }
  if (IsBlank(title)) {
    throw ChecklistError(std::format("Step \"{}\" needs a title.", id));
  }
  auto step = std::make_shared<StepData>();
  step->id = id;
  step->title = title;
  step->kind = kind;
  step->common = common;
  if (std::ranges::any_of(list.steps,
                          [&](const auto& each) { return each->id == id; })) {
    throw ChecklistError(Where(list, *step) +
                         ": this list already has a step with that id.");
  }
  list.steps.push_back(step);
  return step;
}

void CheckFunction(std::string_view id, const Check& check) {
  if (!Access::Begin(check)) {
    throw ChecklistError(std::format(
        "Step \"{}\" needs a check that has a function, such as Moved(...).",
        id));
  }
}

/// What every step has, from any step's options.
ConfirmOptions Common(const auto& options) {
  return {options.text, options.live, options.widgets, options.skipReasons,
          options.page};
}

void AddEnter(json& shown, const EnterOptions& enter,
              const std::string& where) {
  const auto& [unit, low, high, choices, words, text, live, widgets, skip,
               page] = enter;
  if ((words || !choices.empty()) && (!unit.empty() || low || high)) {
    throw ChecklistError(where + ": a unit and range are only for a number.");
  }
  if (words && !choices.empty()) {
    throw ChecklistError(where + ": use choices or words, not both.");
  }
  auto sorted = choices;
  std::ranges::sort(sorted);
  if (std::ranges::adjacent_find(sorted) != sorted.end()) {
    throw ChecklistError(where + ": the same choice is there twice.");
  }
  if (low && high && *low > *high) {
    throw ChecklistError(std::format("{}: low ({}) is above high ({}).", where,
                                     NumberText(*low), NumberText(*high)));
  }
  if (!unit.empty()) {
    shown["unit"] = unit;
  }
  if (low) {
    shown["min"] = *low;
  }
  if (high) {
    shown["max"] = *high;
  }
  shown["value"] = !choices.empty() ? "choice" : words ? "text" : "number";
  if (!choices.empty()) {
    shown["choices"] = choices;
  }
}

void AddDecided(json& shown, const StepData& step, const std::string& where) {
  auto verdict = step.WhoDecides();
  if (!step.check && (IsBlank(step.ask) || verdict != Verdict::OPERATOR)) {
    throw ChecklistError(
        where + " needs a check, or an ask for the operator to decide.");
  }
  if ((verdict == Verdict::ROBOT) != IsBlank(step.ask)) {
    throw ChecklistError(std::format(
        "{}: this verdict {}.", where,
        IsBlank(step.ask) ? "needs a question" : "has no question"));
  }
  if (verdict == Verdict::ROBOT && step.check &&
      Access::NeedsAsk(*step.check)) {
    throw ChecklistError(
        where +
        " needs an ask: this check goes on until the operator answers.");
  }
  if (step.limit && !(*step.limit > 0_s && *step.limit <= MOST_LIMIT)) {
    throw ChecklistError(std::format(
        "{}: the limit is more than 0 and at most {} s, not {}.", where,
        NumberText(MOST_LIMIT.value()), NumberText(step.limit->value())));
  }
  if (verdict != Verdict::ROBOT) {
    shown["verdict"] = verdict == Verdict::BOTH ? "both" : "operator";
    shown["ask"] = step.ask;
  }
  // Going on at once would take away the light or the number before they've
  // seen it.
  if (step.acknowledge.value_or(step.GetReading() != nullptr)) {
    shown["acknowledge"] = true;
  }
  if (step.limit) {
    shown["limit_s"] = step.limit->value();
  }
  if (step.IsRun()) {
    shown["control"] = step.isToggle ? "toggle" : "hold";
    shown["controller"] = Access::Data(*step.button).ToJson();
  }
}

/// A graph on a step shows enough to look back at the whole step.
Widget WithTime(Widget widget, double limit) {
  auto& data = Access::Data(widget);
  if (data.kind != "Graph") {
    return widget;
  }
  // The step at its longest, and time to answer after it. Never less than the
  // step's limit.
  auto own = data.settings.lookup("time_displayed");
  double shows = own && own->is_number() ? own->get_number()
                                         : std::max(GRAPH_SHOWS, limit + 15);
  data.settings["time_displayed"] = std::max(shows, limit);
  if (!data.settings.contains("history_kept")) {
    data.settings["history_kept"] = GRAPH_KEEPS;
  }
  return widget;
}

json StepWidgets(const ChecklistData& list, const StepData& step,
                 const std::string& where) {
  std::vector<Widget> widgets;
  if (step.common.widgets) {
    widgets = *step.common.widgets;
  } else if (auto reading = step.GetReading()) {
    widgets.push_back(Access::ToWidget(
        *reading, std::format("/raptaboard/Checklists/Readings/{}/{}", list.id,
                              step.id)));
  }
  double limit = step.limit ? step.limit->value() : 0;
  for (auto& widget : widgets) {
    widget = WithTime(std::move(widget), limit);
  }
  Page page{"step", "Widgets"};
  try {
    page.Row(widgets);
  } catch (const PageError& e) {
    throw ChecklistError(std::format("{}: {}", where, e.what()));
  }
  for (const auto& [widget, at] : Access::Data(page).placed) {
    const auto& data = Access::Data(widget);
    auto size = PageSize(data);
    if (at.column + size.columns > MOST_CELLS ||
        at.row + size.rows > MOST_CELLS) {
      throw ChecklistError(
          std::format("{}: \"{}\" is outside the {} by {} cells.", where,
                      data.title, MOST_CELLS, MOST_CELLS));
    }
  }
  return Access::Data(page).Containers();
}

json ToJson(const ChecklistData& list, const StepData& step) {
  auto where = Where(list, step);
  auto shown =
      json::object("id", step.id, "kind", step.kind, "title", step.title);
  const auto& [text, live, widgets, skipReasons, page] = step.common;
  if (!text.empty()) {
    shown["text"] = text;
  }
  for (const auto& topic : live) {
    if (!topic.starts_with("/")) {
      throw ChecklistError(std::format(
          "{}: live topic \"{}\" has to start with \"/\".", where, topic));
    }
  }
  if (!live.empty()) {
    shown["live"] = live;
  }
  auto reasons = skipReasons;
  if (step.kind == "enter") {
    AddEnter(shown, step.enter, where);
  } else if (step.IsDecided()) {
    AddDecided(shown, step, where);
  } else if (step.list) {
    const auto& inner = Access::Data(*step.list);
    if (text.empty() && !inner.options.text.empty()) {
      shown["text"] = inner.options.text;
    }
    shown["list"] = inner.id;
    std::ranges::copy(inner.options.skipReasons, std::back_inserter(reasons));
  }
  if (auto placed = StepWidgets(list, step, where); !placed.empty()) {
    shown["widgets"] = placed;
  }
  if (page) {
    shown["page"] = page->Id();
  }
  if (!reasons.empty()) {
    shown["skip_reasons"] = Reasons(where, reasons, ListReasons(list));
  }
  return shown;
}

}  // namespace

Checklist::Checklist(std::string_view id, std::string_view title,
                     const ChecklistOptions& options)
    : m_data{std::make_shared<ChecklistData>()} {
  if (!detail::IsId(id)) {
    throw ChecklistError(
        std::format("Checklist id \"{}\" can only have small letters, digits "
                    "and \"-\" (64 at most).",
                    id));
  }
  if (IsBlank(title)) {
    throw ChecklistError(std::format("Checklist \"{}\" needs a title.", id));
  }
  if (detail::Length(options.version) > MOST_VERSION) {
    throw ChecklistError(std::format(
        "Checklist \"{}\": the version can have at most {} characters.", id,
        MOST_VERSION));
  }
  m_data->id = id;
  m_data->title = title;
  m_data->options = options;
}

const std::string& Checklist::Id() const { return m_data->id; }

const std::string& Checklist::Title() const { return m_data->title; }

void Checklist::Confirm(std::string_view id, std::string_view title,
                        const ConfirmOptions& options) {
  AddStep(*m_data, id, title, "confirm", options);
}

void Checklist::Enter(std::string_view id, std::string_view title,
                      const EnterOptions& options) {
  AddStep(*m_data, id, title, "enter", Common(options))->enter = options;
}

void Checklist::Watch(std::string_view id, std::string_view title,
                      const Check& check, const WatchOptions& options) {
  CheckFunction(id, check);
  auto step = AddStep(*m_data, id, title, "watch", Common(options));
  step->check = check;
  step->ask = options.ask;
  step->verdict = options.verdict;
  step->acknowledge = options.acknowledge;
  step->limit = options.limit;
}

void Checklist::Run(std::string_view id, std::string_view title,
                    const Motion& motion, const ControllerButton& button,
                    wpi::units::second_t limit, const RunOptions& options) {
  if (options.check) {
    CheckFunction(id, *options.check);
  }
  auto step = AddStep(*m_data, id, title, "run", Common(options));
  step->check = options.check;
  step->ask = options.ask;
  step->verdict = options.verdict;
  step->acknowledge = options.acknowledge;
  step->limit = limit;
  step->motion = motion;
  step->button = button;
  step->idle = options.idle;
  step->isToggle = options.toggle;
}

void Checklist::Sublist(const Checklist& checklist,
                        const SublistOptions& options) {
  if (std::ranges::any_of(m_data->steps, [&](const auto& step) {
        return step->list == checklist;
      })) {
    throw ChecklistError(std::format("{} already has the list \"{}\".", Title(),
                                     checklist.Title()));
  }
  auto inside = detail::AllLists(checklist);
  if (std::ranges::find(inside, *this) != inside.end()) {
    throw ChecklistError(
        std::format("\"{}\" can't go in \"{}\": a list would contain itself.",
                    checklist.Title(), Title()));
  }
  AddStep(*m_data, checklist.Id(), checklist.Title(), "list", options)->list =
      checklist;
}

namespace detail {

Verdict StepData::WhoDecides() const {
  return verdict.value_or(IsBlank(ask) ? Verdict::ROBOT
                          : check      ? Verdict::BOTH
                                       : Verdict::OPERATOR);
}

const Reading* StepData::GetReading() const {
  return check ? Access::GetReading(*check) : nullptr;
}

std::vector<Checklist> AllLists(const Checklist& list) {
  std::vector<Checklist> lists{list};
  for (const auto& step : Access::Data(list).steps) {
    if (step->list) {
      for (const auto& inner : AllLists(*step->list)) {
        AddNew(lists, inner);
      }
    }
  }
  return lists;
}

std::vector<Page> AllPages(const Checklist& list) {
  std::vector<Page> pages;
  auto add = [&](const std::optional<Page>& page) {
    if (page) {
      AddNew(pages, *page);
    }
  };
  for (const auto& each : AllLists(list)) {
    const auto& data = Access::Data(each);
    add(data.options.page);
    for (const auto& step : data.steps) {
      add(step->common.page);
    }
  }
  return pages;
}

void OwnMotions(const Checklist& list) {
  const auto& data = Access::Data(list);
  for (const auto& step : data.steps) {
    if (!step->IsRun() || step->owner) {
      continue;
    }
    auto source = step->motion->Source();
    auto owner = source->NewOwner("Checklist: " + step->title);
    try {
      owner->Add(source);
      if (step->idle) {
        owner->Add(step->idle->Source());
        owner->SetIdle(*step->idle->Source());
      }
    } catch (const std::invalid_argument& e) {
      throw ChecklistError(
          std::format("{}: its command (or idle) can't be used here. Make a "
                      "new one for the step. {}",
                      Where(data, *step), e.what()));
    }
    step->owner = std::move(owner);
  }
}

void CheckWhole(const Checklist& list) {
  std::map<std::string, Checklist> lists;
  for (const auto& each : AllLists(list)) {
    if (Access::Data(each).steps.empty()) {
      throw ChecklistError(
          std::format("Checklist \"{}\" has no steps.", each.Title()));
    }
    if (!lists.emplace(each.Id(), each).second) {
      throw ChecklistError(std::format(
          "Two different checklists have the id \"{}\".", each.Id()));
    }
  }
  std::map<std::string, Page> pages;
  for (const auto& page : AllPages(list)) {
    if (Access::Data(page).placed.empty()) {
      throw ChecklistError(std::format("{}: the page \"{}\" has no widgets.",
                                       list.Title(), page.Title()));
    }
    if (!pages.emplace(page.Id(), page).second) {
      throw ChecklistError(
          std::format("{}: two different pages have the id \"{}\". Make it "
                      "once.",
                      list.Title(), page.Id()));
    }
  }
}

json ToJson(const Checklist& list) {
  const auto& data = Access::Data(list);
  const auto& options = data.options;
  auto steps = List();
  for (const auto& step : data.steps) {
    steps.emplace_back(raptaboard::ToJson(data, *step));
  }
  auto shown = json::object("id", data.id, "title", data.title, "when",
                            WhenText(options.when), "skip_reasons",
                            ListReasons(data), "steps", steps);
  if (!options.text.empty()) {
    shown["text"] = options.text;
  }
  if (options.page) {
    shown["page"] = options.page->Id();
  }
  if (!IsBlank(options.version)) {
    shown["version"] = Strip(options.version);
  }
  return shown;
}

}  // namespace detail

}  // namespace raptaboard
