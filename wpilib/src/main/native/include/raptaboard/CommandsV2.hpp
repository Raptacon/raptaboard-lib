#pragma once

// Commands v2 for raptaboard: with this included, a command can be given to
// Checklist::Run and Page::Control. All of it is in this header, so a robot
// project without Commands v2 leaves it out and has nothing missing.

#include <algorithm>
#include <concepts>
#include <exception>
#include <format>
#include <memory>
#include <stdexcept>
#include <string>
#include <string_view>
#include <type_traits>
#include <utility>
#include <vector>

#include <wpi/commands2/Command.hpp>
#include <wpi/commands2/CommandHelper.hpp>
#include <wpi/commands2/CommandPtr.hpp>
#include <wpi/commands2/CommandScheduler.hpp>
#include <wpi/commands2/Subsystem.hpp>
#include <wpi/system/Errors.hpp>

#include "raptaboard/Motion.hpp"

namespace raptaboard {

/// What makes Commands v2 work here. Robot code doesn't need it.
namespace commandsv2 {

/**
 * Owns subsystems through the command scheduler, which gives each one command
 * at a time. While a step or page is up, one command of ours has its subsystems
 * and refuses to be replaced: a normal button for the same subsystem does
 * nothing, and its default command stays off. The team's own command runs
 * inside it.
 */
class CommandOwner final : public MotorOwner {
 public:
  explicit CommandOwner(std::string_view name);
  ~CommandOwner() override { Release(); }
  CommandOwner(const CommandOwner&) = delete;
  CommandOwner& operator=(const CommandOwner&) = delete;

  void Add(const std::shared_ptr<MotionSource>& motion) override;
  void SetIdle(const MotionSource& motion) override;
  std::string Take() override;
  bool IsLost() const override { return m_isLost; }
  void Move(const MotionSource* motion) override;
  bool IsFinished() const override { return m_told && m_over == m_told; }
  std::exception_ptr Failure() const override { return m_failure; }
  const std::vector<std::string>& Others() const override { return m_others; }
  void Release() override;

 private:
  /// If nobody calls Move() any more, the motors stop after this many of the
  /// scheduler's loops.
  static constexpr int LOOPS_WITHOUT_WORD = 3;

  /// The command that has the subsystems.
  class Holder final
      : public wpi::cmd::CommandHelper<wpi::cmd::Command, Holder> {
   public:
    explicit Holder(CommandOwner* owner) : m_owner{owner} {}
    InterruptionBehavior GetInterruptionBehavior() const override {
      return InterruptionBehavior::CANCEL_INCOMING;
    }
    void Initialize() override { m_owner->Begin(); }
    void Execute() override { m_owner->Loop(); }
    void End(bool) override {
      m_owner->Stop(true);
      m_owner->m_isLost = !m_owner->m_isLettingGo;
    }

   private:
    CommandOwner* m_owner;
  };

  std::string InTheWay() const;
  void Notice(const wpi::cmd::Command& command);
  void Begin();
  void Loop();
  void Run();
  void Stop(bool interrupted);
  void Fail(std::string_view when);

  wpi::cmd::CommandScheduler& m_scheduler =
      wpi::cmd::CommandScheduler::GetInstance();
  std::string m_name;
  Holder m_holder{this};
  std::vector<std::shared_ptr<MotionSource>> m_motions;
  /// The names of the team's own commands that started since the last loop.
  std::vector<std::string> m_started;
  std::vector<std::string> m_others;
  wpi::cmd::Command* m_idle = nullptr;
  wpi::cmd::Command* m_told = nullptr;
  wpi::cmd::Command* m_running = nullptr;
  /// The one that ended by itself or failed, which isn't started again until
  /// something else is wanted.
  wpi::cmd::Command* m_over = nullptr;
  int m_loopsLeft = 0;
  bool m_isLettingGo = false;
  bool m_isLost = false;
  std::exception_ptr m_failure;
  /// The scheduler keeps what it calls forever, which has to see when this has
  /// gone.
  std::shared_ptr<CommandOwner*> m_self = std::make_shared<CommandOwner*>(this);
};

/// A command that raptaboard runs, and what to own besides its own subsystems.
class CommandMotion final : public MotionSource {
 public:
  CommandMotion(wpi::cmd::CommandPtr&& command,
                std::vector<wpi::cmd::Subsystem*> alsoOwn)
      : m_command{std::move(command)}, m_alsoOwn{std::move(alsoOwn)} {
    if (m_command.get()->GetRequirements().empty()) {
      throw std::invalid_argument(
          std::format("The command \"{}\" has no subsystem, so nothing would "
                      "keep other commands off it.",
                      m_command.get()->GetName()));
    }
  }

  std::unique_ptr<MotorOwner> NewOwner(std::string_view name) override {
    return std::make_unique<CommandOwner>(name);
  }

  wpi::cmd::Command* Command() const { return m_command.get(); }
  const std::vector<wpi::cmd::Subsystem*>& AlsoOwn() const { return m_alsoOwn; }

 private:
  wpi::cmd::CommandPtr m_command;
  std::vector<wpi::cmd::Subsystem*> m_alsoOwn;
};

inline CommandOwner::CommandOwner(std::string_view name) : m_name{name} {
  m_holder.SetName(name);
  m_scheduler.OnCommandInitialize(
      [self = std::weak_ptr{m_self}](const wpi::cmd::Command& command) {
        if (auto owner = self.lock()) {
          (*owner)->Notice(command);
        }
      });
}

inline void CommandOwner::Add(const std::shared_ptr<MotionSource>& motion) {
  auto ours = dynamic_cast<CommandMotion*>(motion.get());
  if (!ours) {
    throw std::invalid_argument(
        m_name + ": its motions have to come from one command framework.");
  }
  auto command = ours->Command();
  if (command->IsComposed() || m_scheduler.IsScheduled(command)) {
    throw std::invalid_argument(
        std::format("The command \"{}\" is already used somewhere else.",
                    command->GetName()));
  }
  command->SetComposed(true);
  m_motions.push_back(motion);
  m_holder.AddRequirements(command->GetRequirements());
  for (auto subsystem : ours->AlsoOwn()) {
    m_holder.AddRequirements(subsystem);
  }
}

inline void CommandOwner::SetIdle(const MotionSource& motion) {
  m_idle = dynamic_cast<const CommandMotion&>(motion).Command();
}

inline std::string CommandOwner::Take() {
  if (!m_scheduler.IsScheduled(&m_holder)) {
    m_scheduler.Schedule(&m_holder);
  }
  return m_scheduler.IsScheduled(&m_holder) ? "" : InTheWay();
}

inline std::string CommandOwner::InTheWay() const {
  auto requirements = m_holder.GetRequirements();
  for (auto subsystem : requirements) {
    auto other = m_scheduler.Requiring(subsystem);
    if (other && other->GetInterruptionBehavior() ==
                     wpi::cmd::Command::InterruptionBehavior::CANCEL_INCOMING) {
      return std::format("{} is using the {}: stop it first", other->GetName(),
                         subsystem->GetName());
    }
  }
  return "The robot's commands are turned off";
}

inline void CommandOwner::Move(const MotionSource* motion) {
  m_told =
      motion ? dynamic_cast<const CommandMotion&>(*motion).Command() : nullptr;
  m_loopsLeft = motion ? LOOPS_WITHOUT_WORD : 0;
  // Those from this loop count too: a normal button on the same button starts
  // its command just before we see the press.
  auto started = std::exchange(m_started, {});
  if (!motion) {
    return;
  }
  for (const auto& name : started) {
    if (std::ranges::find(m_others, name) != m_others.end()) {
      continue;
    }
    m_others.push_back(name);
    WPILIB_ReportWarning(
        "{} also started while raptaboard ran motors ({}). If a button did "
        "that, make it work only in Teleop",
        name, m_name);
  }
}

inline void CommandOwner::Release() {
  m_loopsLeft = 0;
  m_isLettingGo = true;
  m_scheduler.Cancel(&m_holder);
  m_isLettingGo = false;
  m_isLost = false;
  m_started.clear();
  m_others.clear();
}

/// Notes the team's own commands that start: perhaps their buttons work in
/// every mode.
inline void CommandOwner::Notice(const wpi::cmd::Command& command) {
  if (!m_scheduler.IsScheduled(&m_holder) ||
      dynamic_cast<const Holder*>(&command)) {
    return;
  }
  auto needs = command.GetRequirements();
  bool isDefault = std::any_of(
      needs.begin(), needs.end(), [&](const wpi::cmd::Subsystem* subsystem) {
        return subsystem->GetDefaultCommand() == &command;
      });
  if (!needs.empty() && !isDefault) {
    m_started.push_back(command.GetName());
  }
}

inline void CommandOwner::Begin() {
  m_loopsLeft = 0;
  m_running = nullptr;
  m_over = nullptr;
  m_isLost = false;
}

inline void CommandOwner::Loop() {
  try {
    Run();
  } catch (...) {
    // It must not stop the robot's code from here: whoever told it to run
    // decides that.
    Fail("");
    m_over = m_running ? m_running : m_told;
    Stop(true);
  }
}

/// One loop of what it's told to run.
inline void CommandOwner::Run() {
  auto wanted = m_loopsLeft > 0 ? m_told : m_idle;
  m_loopsLeft = std::max(0, m_loopsLeft - 1);
  if (wanted != m_over) {
    m_over = nullptr;
  }
  if (m_running && m_running != wanted) {
    Stop(true);
  }
  if (!wanted || wanted == m_over) {
    return;
  }
  if (!m_running) {
    m_running = wanted;
    m_failure = nullptr;
    wanted->Initialize();
  }
  wanted->Execute();
  if (wanted->IsFinished()) {
    Stop(false);
    m_over = wanted;
  }
}

inline void CommandOwner::Stop(bool interrupted) {
  auto running = std::exchange(m_running, nullptr);
  if (!running) {
    return;
  }
  try {
    running->End(interrupted);
  } catch (...) {
    Fail(" while ending");
  }
}

/// Keeps what is being thrown now.
inline void CommandOwner::Fail(std::string_view when) {
  m_failure = std::current_exception();
  WPILIB_ReportError(wpi::err::Error, "raptaboard: a command failed{} ({}): {}",
                     when, m_name, detail::Words(m_failure));
}

}  // namespace commandsv2

/// A command as a function of a subsystem gives it: shooter.SpinAt(2000).
template <>
struct MotionFrom<wpi::cmd::CommandPtr> {
  static std::shared_ptr<MotionSource> Make(
      wpi::cmd::CommandPtr&& command,
      std::convertible_to<wpi::cmd::Subsystem*> auto... alsoOwn) {
    return std::make_shared<commandsv2::CommandMotion>(
        std::move(command), std::vector<wpi::cmd::Subsystem*>{alsoOwn...});
  }
};

/// A command that's a class of its own: SpinCommand{&shooter, 2000}.
template <std::derived_from<wpi::cmd::Command> T>
struct MotionFrom<T> {
  static std::shared_ptr<MotionSource> Make(
      T&& command, std::convertible_to<wpi::cmd::Subsystem*> auto... alsoOwn) {
    return MotionFrom<wpi::cmd::CommandPtr>::Make(std::move(command).ToPtr(),
                                                  alsoOwn...);
  }
};

}  // namespace raptaboard
