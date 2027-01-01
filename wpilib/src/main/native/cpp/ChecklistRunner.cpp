#include <format>
#include <memory>
#include <string>
#include <utility>

#include <wpi/system/Errors.hpp>

#include "Internal.hpp"

namespace raptaboard::detail {

ChecklistRunner::ChecklistRunner(wpi::nt::NetworkTableInstance nt,
                                 std::string_view code, Failures& failures,
                                 std::function<void(const Page&)> addPage,
                                 std::function<void()> giveWay)
    : m_nt{nt},
      m_code{code},
      m_failures{failures},
      m_addPage{std::move(addPage)},
      m_motors{failures, std::move(giveWay)},
      m_runTopic{nt.GetStringTopic("/raptaboard/Checklists/Run")
                     .SubscribeEx("json", "")},
      m_offer{nt.GetStringTopic("/raptaboard/Checklists/Offer").Publish()} {
  m_offer.Set("");
}

void ChecklistRunner::Add(const Checklist& list) {
  CheckWhole(list);
  auto lists = AllLists(list);
  // All of them are checked before any is sent.
  std::vector<std::string> texts;
  for (const auto& each : lists) {
    auto there = m_lists.find(each.Id());
    if (there != m_lists.end() && there->second != each) {
      throw ChecklistError(std::format(
          "There is already another checklist with the id \"{}\".", each.Id()));
    }
    auto shown = ToJson(each);
    if (!m_code.empty()) {
      shown["code"] = m_code;
    }
    texts.push_back(shown.to_string());
  }
  for (const auto& each : lists) {
    OwnMotions(each);
  }
  for (const auto& page : AllPages(list)) {
    m_addPage(page);
  }
  for (size_t i = 0; i < lists.size(); ++i) {
    m_lists.insert_or_assign(lists[i].Id(), lists[i]);
    Publish("Lists/" + lists[i].Id(), texts[i]);
  }
}

void ChecklistRunner::Offer(const Checklist& list) {
  auto there = m_lists.find(list.Id());
  if (there == m_lists.end() || there->second != list) {
    throw ChecklistError(std::format(
        "Add the checklist \"{}\" before offering it.", list.Title()));
  }
  if (!IsGoing()) {
    m_offer.Set(list.Id());
  }
}

void ChecklistRunner::Update(wpi::units::second_t now) {
  ReadRun(now);
  if (m_open) {
    const auto& step = *m_open->Step();
    m_open->Update(now, IsTrue(m_run, "answered"),
                   step.IsRun() ? m_motors.Look(m_open->Step()) : Hands{});
    ShowReading(step);
    auto about = "step " + step.id;
    if (!m_open->Error().empty()) {
      m_failures.Tell(about, std::format("Step \"{}\" failed: {}", step.title,
                                         m_open->Error()));
    } else if (m_open->IsDone()) {
      m_failures.Clear(about);
    }
  }
  // Until the step is closed, also while the operator answers: normal buttons
  // stay off its subsystems.
  m_motors.Follow(m_open && m_open->Step()->IsRun() ? m_open->Step() : nullptr,
                  m_open && m_open->IsMoving());
  ShowStep();
}

bool ChecklistRunner::IsGoing() const {
  return !m_run.get_object().empty() && !m_run.contains("result");
}

void ChecklistRunner::ReadRun(wpi::units::second_t now) {
  // Once raptaboard has gone, so has its topic: nothing is open then.
  auto text = m_runTopic.GetTopic().Exists() ? m_runTopic.Get() : "";
  if (text != m_runText) {
    m_runText = text;
    m_run = Object();
    if (!text.empty()) {
      auto run = json::parse(text);
      if (run && run->is_object()) {
        m_run = *run;
      } else {
        WPILIB_ReportWarning("raptaboard: a checklist's run that isn't one");
      }
    }
    if (IsGoing()) {
      m_offer.Set("");
    }
  }
  if (!IsTrue(m_run, "open")) {
    m_opened.reset();
    m_open.reset();
    return;
  }
  auto part = [&](std::string_view key) {
    auto found = m_run.lookup(key);
    return found ? *found : json{};
  };
  std::pair opened{part("id"), part("turn")};
  if (m_opened != opened) {
    m_opened = opened;
    m_open.reset();
    if (auto step = Find()) {
      m_open.emplace(step, now, m_failures);
    }
  }
}

std::string ChecklistRunner::Innermost() const {
  auto path = m_run.lookup("path");
  if (!path || !path->is_array() || path->get_array().empty()) {
    return "";
  }
  const auto& last = path->get_array().back();
  return last.is_string() ? last.get_string() : "";
}

std::shared_ptr<StepData> ChecklistRunner::Find() const {
  auto list = m_lists.find(Innermost());
  auto id = TextIn(m_run, "step");
  if (list != m_lists.end() && id) {
    for (const auto& step : Access::Data(list->second).steps) {
      if (step->id == *id && step->IsDecided()) {
        return step;
      }
    }
  }
  return nullptr;
}

void ChecklistRunner::ShowStep() {
  auto shown = Object();
  if (m_opened) {
    shown["run"] = m_opened->first;
    shown["turn"] = m_opened->second;
    if (m_open) {
      m_open->AddTo(shown);
    } else {
      shown["phase"] = "blocked";
      shown["message"] =
          "The robot's code doesn't have this step any more. Skip it, or end "
          "the checklist and start it again";
    }
  }
  Publish("Step", shown.to_string());
}

void ChecklistRunner::ShowReading(const StepData& step) {
  auto reading = step.GetReading();
  if (!reading) {
    return;
  }
  auto name = std::format("/raptaboard/Checklists/Readings/{}/{}", Innermost(),
                          step.id);
  try {
    if (Access::IsNumber(*reading)) {
      double value = Access::ReadNumber(*reading);
      if (!m_numbers.contains(name)) {
        m_numbers[name] = m_nt.GetDoubleTopic(name).Publish();
      }
      m_numbers[name].Set(value);
    } else {
      bool value = Access::ReadLight(*reading);
      if (!m_lights.contains(name)) {
        m_lights[name] = m_nt.GetBooleanTopic(name).Publish();
      }
      m_lights[name].Set(value);
    }
  } catch (...) {
    // The check fails its step with the reason.
  }
}

void ChecklistRunner::Publish(const std::string& name,
                              const std::string& text) {
  auto sent = m_sent.find(name);
  if (sent != m_sent.end() && sent->second == text) {
    return;
  }
  m_sent[name] = text;
  if (!m_published.contains(name)) {
    m_published[name] = m_nt.GetStringTopic("/raptaboard/Checklists/" + name)
                            .PublishEx("json", Object(), {.sendAll = true});
  }
  m_published[name].Set(text);
}

}  // namespace raptaboard::detail
