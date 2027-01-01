#include <exception>
#include <format>
#include <memory>
#include <stdexcept>
#include <string>
#include <utility>

#include "Internal.hpp"

namespace raptaboard::detail {

OpenStep::OpenStep(std::shared_ptr<StepData> step, wpi::units::second_t now,
                   const Failures& failures)
    : m_step{std::move(step)}, m_failures{failures}, m_looked{now} {
  if (m_step->IsRun()) {
    m_phase = Phase::BLOCKED;
  } else {
    Begin();
  }
}

std::string_view OpenStep::PhaseText(Phase phase) {
  switch (phase) {
    case Phase::WAITING:
      return "waiting";
    case Phase::ASKING:
      return "asking";
    case Phase::BLOCKED:
      return "blocked";
    case Phase::READY:
      return "ready";
    case Phase::RUNNING:
      return "running";
    case Phase::DONE:
      return "done";
  }
  return "";
}

void OpenStep::AddTo(json& says) const {
  says["phase"] = PhaseText(m_phase);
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

void OpenStep::Update(wpi::units::second_t now, bool answered,
                      const Hands& hands) {
  if (IsDone()) {
    return;
  }
  if (m_step->IsRun()) {
    m_looked = now;
    RunMotors(now, hands);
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

/// One loop of a step that runs motors and isn't decided yet.
void OpenStep::RunMotors(wpi::units::second_t now, const Hands& hands) {
  if (IsMoving() && !hands.failed.empty()) {
    Break("The command failed: " + hands.failed);
    return;
  }
  if (hands.isStopped || !hands.blocked.empty()) {
    if (IsMoving() && m_seen) {
      Decide(*m_seen);
      return;
    }
    if (IsMoving() && hands.isStopped) {
      m_whyStopped = "Something else stopped it. ";
    }
    m_isLooking = false;
    m_isArmed = false;
    m_isOn = false;
    m_phase = Phase::BLOCKED;
    m_message = hands.blocked;
    if (!hands.blocked.empty()) {
      m_whyStopped = "";
      return;
    }
  }
  auto button = Access::Data(*m_step->button).Text();
  if (!m_isArmed) {
    m_wasPressed = hands.isPressed;
    m_isArmed = !hands.isPressed;
    if (hands.isPressed) {
      m_phase = Phase::BLOCKED;
      m_message = std::format("{}Let go of {} first", m_whyStopped, button);
      return;
    }
  }
  if (!m_step->isToggle) {
    m_isOn = hands.isPressed;
  } else if (hands.isPressed && !m_wasPressed) {
    m_isOn = !m_isOn;
  }
  m_wasPressed = hands.isPressed;

  if (m_isOn && !IsMoving()) {
    Start(now);
  } else if (m_isOn) {
    GoOn(now);
  } else if (IsMoving()) {
    LetGo(now);
  }
  if (IsDone()) {
    return;
  }
  auto also =
      hands.also.empty() ? "" : "\nAlso started: " + Join(hands.also, ", ");
  if (IsMoving()) {
    m_message = WhileRunning() + also;
  } else {
    m_phase = Phase::READY;
    m_message = std::format("{}{} {} to start{}", m_whyStopped,
                            m_step->isToggle ? "Press" : "Hold", button, also);
  }
}

void OpenStep::Start(wpi::units::second_t now) {
  m_phase = Phase::RUNNING;
  m_ranFrom = now;
  m_whyStopped = "";
  m_checkSays = "";
  m_seen.reset();
  if (m_step->check) {
    Begin();
    NoteWhatItSays();
  }
}

/// The motors run: looks at the check and the time.
void OpenStep::GoOn(wpi::units::second_t now) {
  bool isLast = now - m_ranFrom >= *m_step->limit;
  if (m_isLooking) {
    // The question is answered once the motors have stopped, so a check that
    // asks is told yes.
    DoLook({.now = now, .answered = true, .last = isLast});
    NoteWhatItSays();
  }
  if (!isLast || IsDone()) {
    return;
  }
  auto time = NumberText(m_step->limit->value()) + " s";
  if (m_seen) {
    Decide(*m_seen);
  } else if (!m_step->check) {
    Decide(Progress::Pass("ran for " + time));
  } else {
    Decide(Progress::Fail("", "Took longer than " + time));
  }
}

void OpenStep::LetGo(wpi::units::second_t now) {
  if (!m_step->check) {
    Decide(Progress::Pass(
        std::format("ran for {} s", SecondsText(now - m_ranFrom))));
  } else if (m_seen) {
    Decide(*m_seen);
  } else {
    m_isLooking = false;
    m_phase = Phase::READY;
    m_whyStopped = "Stopped before it was done. ";
  }
}

/// What to tell the operator while the motors run.
std::string OpenStep::WhileRunning() const {
  auto button = Access::Data(*m_step->button).Text();
  bool isToggle = m_step->isToggle;
  if (!m_seen && m_step->check) {
    auto keep = isToggle ? std::format("Press {} to stop", button)
                         : "Keep holding " + button;
    return m_checkSays.empty() ? keep : keep + ". " + m_checkSays;
  }
  // Their turn: the question now, so they know what to look at, and the answer
  // once it has stopped.
  std::string found;
  if (m_seen && !Access::Measured(*m_seen).empty()) {
    found = std::format("The robot saw {}. ", Access::Measured(*m_seen));
  }
  return std::format(
      "{}{} and look:\n{}\n{}", found,
      isToggle ? "Leave it running" : "Keep holding " + button, m_step->ask,
      isToggle ? std::format("Press {} to stop it and answer", button)
               : "Let go to answer");
}

/// The check says what to do through the phase and message, which are the
/// motors' while they run.
void OpenStep::NoteWhatItSays() {
  if (m_isLooking) {
    m_checkSays = m_message;
    m_phase = Phase::RUNNING;
  }
}

void OpenStep::Begin() {
  m_try = nullptr;
  m_isLooking = true;
  DoLook({.now = m_looked});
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
    Break("The check failed: " + words);
    return;
  }
  switch (Access::GetKind(*says)) {
    case Access::Kind::DONE:
      Find(*says);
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

/// The check is finished. With motors running, the operator may have yet to
/// look.
void OpenStep::Find(const Progress& found) {
  auto verdict = m_step->WhoDecides();
  if (IsMoving() && (verdict == Verdict::OPERATOR ||
                     (verdict == Verdict::BOTH && Access::Passed(found)))) {
    // The robot is content: the motors run on until the operator lets go.
    m_isLooking = false;
    m_seen = found;
    return;
  }
  Decide(found);
}

void OpenStep::Break(const std::string& error) {
  m_error = error;
  Decide(Progress::Fail("", error));
}

void OpenStep::Decide(const Progress& found) {
  m_isLooking = false;
  m_found = found;
  m_phase = Phase::DONE;
  m_message = "";
}

}  // namespace raptaboard::detail
