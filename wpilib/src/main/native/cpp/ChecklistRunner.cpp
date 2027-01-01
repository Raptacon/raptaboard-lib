#include <exception>
#include <format>
#include <memory>
#include <stdexcept>
#include <string>
#include <utility>

#include <wpi/system/Errors.hpp>

#include "Internal.hpp"

namespace raptaboard::detail {

OpenStep::OpenStep(std::shared_ptr<StepData> step, wpi::units::second_t now,
                   const Failures& failures)
    : m_step{std::move(step)}, m_failures{failures}, m_looked{now} {
  DoLook({.now = now});
}

void OpenStep::AddTo(json& says) const {
  says["phase"] = m_phase == Phase::WAITING  ? "waiting"
                  : m_phase == Phase::ASKING ? "asking"
                                             : "done";
  if (!m_message.empty()) {
    says["message"] = m_message;
  }
  if (!m_found) {
    return;
  }
  bool passed = Access::Passed(*m_found);
  says["passed"] = passed;
  if (const auto& measured = Access::Measured(*m_found); !measured.empty()) {
    says["measured"] = measured;
  }
  if (const auto& why = Access::Reason(*m_found); !why.empty() && !passed) {
    says["reason"] = why;
  }
  // What the sensor reads now, as it may go on after the check has passed.
  if (auto reading = m_step->GetReading()) {
    try {
      if (auto amount = Access::Amount(*reading); !amount.empty()) {
        says["reads"] = amount;
      }
    } catch (...) {
      // It worked when the check looked.
    }
  }
}

void OpenStep::Update(wpi::units::second_t now, bool answered) {
  if (IsDone()) {
    return;
  }
  if (answered && m_phase == Phase::ASKING) {
    // It carries on from here.
    m_answered = true;
    m_phase = Phase::WAITING;
    m_message = "";
  }
  // Waiting for an answer doesn't use up the step's time.
  bool isWaiting = m_phase == Phase::WAITING;
  if (isWaiting) {
    m_waited += now - m_looked;
  }
  m_looked = now;
  bool isLast = m_step->limit && m_waited >= *m_step->limit && isWaiting;
  DoLook({.now = now, .answered = m_answered, .last = isLast});
  if (isLast && m_phase == Phase::WAITING) {
    Decide(Progress::Fail("", std::format("Took longer than {} s",
                                          NumberText(m_step->limit->value()))));
  }
}

void OpenStep::DoLook(const Look& look) {
  std::optional<Progress> says;
  try {
    if (!m_try) {
      m_try = Access::Begin(*m_step->check)();
    }
    says = m_try(look);
  } catch (...) {
    auto words = Words(std::current_exception());
    if (m_failures.IsStrict()) {
      std::throw_with_nested(
          std::runtime_error(std::format("The check of the step \"{}\" ({}) "
                                         "fails: {}",
                                         m_step->title, m_step->id, words)));
    }
    // It must not stop the robot's code.
    m_error = "The check failed: " + words;
    Decide(Progress::Fail("", m_error));
    return;
  }
  switch (Access::GetKind(*says)) {
    case Access::Kind::DONE:
      Decide(*says);
      break;
    case Access::Kind::WAITING:
      m_phase = Phase::WAITING;
      m_message = Access::Message(*says);
      break;
    case Access::Kind::ASKING:
      if (m_step->WhoDecides() == Verdict::ROBOT) {
        m_answered = true;  // There's no question on the step.
      } else if (!m_answered) {
        m_phase = Phase::ASKING;
        m_message = Access::Message(*says);
      }
      break;
  }
}

void OpenStep::Decide(const Progress& found) {
  m_found = found;
  m_phase = Phase::DONE;
  m_message = "";
}

ChecklistRunner::ChecklistRunner(wpi::nt::NetworkTableInstance nt,
                                 std::string_view code, Failures& failures,
                                 std::function<void(const Page&)> addPage)
    : m_nt{nt},
      m_code{code},
      m_failures{failures},
      m_addPage{std::move(addPage)},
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
    m_open->Update(now, IsTrue(m_run, "answered"));
    const auto& step = m_open->Step();
    ShowReading(step);
    auto about = "step " + step.id;
    if (!m_open->Error().empty()) {
      m_failures.Tell(about, std::format("Step \"{}\" failed: {}", step.title,
                                         m_open->Error()));
    } else if (m_open->IsDone()) {
      m_failures.Clear(about);
    }
  }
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
