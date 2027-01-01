#include <algorithm>
#include <format>
#include <iterator>
#include <map>
#include <memory>
#include <optional>
#include <set>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include <wpi/driverstation/RobotState.hpp>

#include "Internal.hpp"

namespace raptaboard::detail {

bool rules::MayRun() {
  return wpi::RobotState::IsUtilityEnabled() &&
         !wpi::RobotState::IsFMSAttached();
}

std::vector<std::string> rules::Unplugged(
    const std::vector<ControllerButton>& buttons) {
  std::map<int, std::string> missing;
  for (const auto& button : buttons) {
    if (const auto& data = Access::Data(button); !data.IsConnected()) {
      missing[data.port] = data.ToPlugIn();
    }
  }
  std::vector<std::string> controllers;
  for (const auto& [port, text] : missing) {
    controllers.push_back(text);
  }
  return controllers;
}

std::string rules::ToDoFirst(const std::vector<ControllerButton>& buttons) {
  if (wpi::RobotState::IsFMSAttached()) {
    return "Motors can't be tested on the field: the FMS is connected";
  }
  auto actions = Unplugged(buttons);
  for (auto& controller : actions) {
    controller = "Plug in " + controller;
  }
  if (!wpi::RobotState::IsUtility()) {
    actions.push_back("Pick Utility mode in the Driver Station");
  }
  if (!MayRun()) {
    actions.push_back("Check that everyone is clear of the robot");
    actions.push_back("Click Enable in the Driver Station");
  }
  if (actions.size() > 1) {
    for (size_t i = 0; i < actions.size(); ++i) {
      actions[i] = std::format("{}. {}", i + 1, actions[i]);
    }
  }
  return Join(actions, "\n");
}

StepMotors::~StepMotors() {
  if (m_up) {
    m_up->owner->Release();
  }
}

Hands StepMotors::Look(const std::shared_ptr<StepData>& step) {
  auto& owner = *step->owner;
  if (m_up != step) {
    Release();
    m_up = step;
  }
  m_giveWay();
  m_failures.Check(owner);
  auto first = rules::ToDoFirst({*step->button});
  if (!rules::MayRun()) {
    Release();
    return {.blocked = first};
  }
  bool isLost = owner.IsLost();
  if (auto inTheWay = owner.Take(); !inTheWay.empty()) {
    return {.blocked = inTheWay};
  }
  if (!first.empty()) {
    return {.blocked = first};
  }
  auto failure = owner.Failure();
  return {.isPressed = Access::Data(*step->button).IsPressed(),
          .isStopped = isLost,
          .also = owner.Others(),
          .failed = failure ? Words(failure) : ""};
}

void StepMotors::Follow(const std::shared_ptr<StepData>& step, bool isMoving) {
  if (!step || step != m_up) {
    Release();
    return;
  }
  m_up->owner->Move(isMoving ? step->motion->Source().get() : nullptr);
}

void StepMotors::Release() {
  if (auto up = std::exchange(m_up, nullptr)) {
    up->owner->Release();
    m_failures.Check(*up->owner);
  }
}

PageMotors::~PageMotors() {
  if (m_up) {
    Up().owner->Release();
  }
}

PageData& PageMotors::Up() const { return Access::Data(*m_up); }

std::set<size_t> PageMotors::All() const {
  std::set<size_t> all;
  for (size_t i = 0; i < Up().controls.size(); ++i) {
    all.insert(i);
  }
  return all;
}

std::vector<ControllerButton> PageMotors::Buttons() const {
  std::vector<ControllerButton> buttons;
  for (const auto& control : Up().controls) {
    buttons.push_back(control.button);
  }
  return buttons;
}

std::string PageMotors::About(size_t control) const {
  return std::format("{}, \"{}\"", Up().title, Up().controls[control].title);
}

void PageMotors::GiveWay() {
  m_wait = LOOPS_TO_WAIT;
  Release();
}

json PageMotors::Look(const std::optional<Page>& open,
                      wpi::units::second_t now) {
  m_wait = std::max(0, m_wait - 1);
  auto page = open && !Access::Data(*open).controls.empty()
                  ? open
                  : std::optional<Page>{};
  if (page != m_up) {
    Release();
    m_up = page;
    m_down = page ? All() : std::set<size_t>{};
    m_whyStopped = "";
  }
  if (!page) {
    return Object();
  }
  auto& owner = *Up().owner;
  m_failures.Check(owner);
  if (m_wait > 0) {
    return Blocked("The checklist's step has the motors now");
  }
  if (!rules::MayRun()) {
    return Blocked(rules::ToDoFirst(Buttons()));
  }
  if (owner.IsLost()) {
    Stop("Something else stopped it");
  }
  if (auto inTheWay = owner.Take(); !inTheWay.empty()) {
    return Blocked(inTheWay);
  }
  Press(now);
  owner.Move(m_running ? Up().controls[*m_running].motion.Source().get()
                       : nullptr);
  return Says();
}

void PageMotors::Press(wpi::units::second_t now) {
  const auto& controls = Up().controls;
  std::set<size_t> there;
  std::set<size_t> pressed;
  std::set<size_t> fresh;
  for (size_t i = 0; i < controls.size(); ++i) {
    const auto& button = Access::Data(controls[i].button);
    if (!button.IsConnected()) {
      continue;
    }
    there.insert(i);
    if (button.IsPressed()) {
      pressed.insert(i);
      if (!m_down.contains(i)) {
        fresh.insert(i);
      }
    }
  }
  // A controller plugged back in starts nothing either.
  m_down = All();
  std::erase_if(m_down, [&](size_t i) {
    return there.contains(i) && !pressed.contains(i);
  });
  if (!m_running) {
    if (!fresh.empty()) {
      m_running = *fresh.begin();
      m_ranFrom = now;
      m_whyStopped = "";
      m_failures.Clear(About(*m_running));
    }
    return;
  }
  auto running = *m_running;
  const auto& control = controls[running];
  if (!there.contains(running)) {
    Stop("Its controller was unplugged");
  } else if (control.isToggle ? fresh.contains(running)
                              : !pressed.contains(running)) {
    Stop("");
  } else if (auto failure = Up().owner->Failure()) {
    auto why = "its command failed: " + Words(failure);
    auto about = About(running);
    m_failures.Tell(about, std::format("{} stopped: {}", about, why));
    Stop(std::format("{}: {}", control.title, why));
  } else if (Up().owner->IsFinished()) {
    Stop(control.title + ": done");
  } else if (now - m_ranFrom >= control.limit) {
    Stop(std::format("Stopped after {} s", NumberText(control.limit.value())));
  }
}

json PageMotors::Says() const {
  const auto& controls = Up().controls;
  const auto& others = Up().owner->Others();
  auto also = others.empty() ? "" : "Also started: " + Join(others, ", ");
  auto text = [&](size_t i) { return Access::Data(controls[i].button).Text(); };
  if (m_running) {
    const auto& control = controls[*m_running];
    auto state =
        State("running", {std::format("{}. {} {} to stop", control.title,
                                      control.isToggle ? "Press" : "Let go of",
                                      text(*m_running)),
                          also});
    state["running"] = *m_running;
    return state;
  }
  auto plug = Join(rules::Unplugged(Buttons()), " and ");
  bool isAnyThere = false;
  for (size_t i = 0; i < controls.size(); ++i) {
    if (!Access::Data(controls[i].button).IsConnected()) {
      continue;
    }
    isAnyThere = true;
    if (m_down.contains(i)) {
      return State(
          "blocked",
          {m_whyStopped, std::format("Let go of {} first", text(i)), also});
    }
  }
  if (!isAnyThere) {
    return State("blocked", {m_whyStopped, "Plug in " + plug});
  }
  return State(
      "ready",
      {m_whyStopped.empty() ? "Ready: the buttons work now" : m_whyStopped,
       plug.empty() ? "" : std::format("Plug in {} for the rest", plug), also});
}

json PageMotors::Blocked(const std::string& why) {
  Release();
  // One held through this starts nothing afterwards.
  m_down = All();
  m_whyStopped = "";
  return State("blocked", {why});
}

json PageMotors::State(std::string_view phase,
                       const std::vector<std::string>& says) const {
  std::vector<std::string> parts;
  std::ranges::copy_if(says, std::back_inserter(parts),
                       [](const auto& each) { return !each.empty(); });
  return json::object("page", m_up->Id(), "phase", phase, "message",
                      Join(parts, ". "));
}

void PageMotors::Stop(const std::string& why) {
  m_running.reset();
  m_whyStopped = why;
}

void PageMotors::Release() {
  m_running.reset();
  if (m_up) {
    Up().owner->Release();
    m_failures.Check(*Up().owner);
  }
}

}  // namespace raptaboard::detail
