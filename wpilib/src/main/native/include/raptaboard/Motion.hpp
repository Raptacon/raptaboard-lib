#pragma once

#include <exception>
#include <memory>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace raptaboard {

class MotionSource;

/**
 * Has the subsystems of one step or page while it's up, keeps everything else
 * off them, and runs a motion only when told to.
 *
 * Only a part of this library for another command framework implements it.
 * conformance/motors.json says what it has to do.
 */
class MotorOwner {
 public:
  virtual ~MotorOwner() = default;

  /// Takes a motion in. From here it only runs in this one. Its subsystems are
  /// owned too. Throws std::invalid_argument if it's already used somewhere
  /// else, or is of another kind.
  virtual void Add(const std::shared_ptr<MotionSource>& motion) = 0;

  /// Chooses what runs whenever nothing else is told to. It was added before.
  virtual void SetIdle(const MotionSource& motion) = 0;

  /// Takes the subsystems, if it doesn't have them yet. Returns why it can't,
  /// for the operator, or nothing if it has them.
  virtual std::string Take() = 0;

  /// Whether something else took the subsystems away since Take(), such as a
  /// "cancel all" button. True until they're taken again or given back.
  virtual bool IsLost() const = 0;

  /// Says what may run, or nullptr to stop. It's said again every loop, and
  /// when it no longer is, the motors stop.
  virtual void Move(const MotionSource* motion) = 0;

  /// Whether the motion it's told to run has ended by itself. It isn't started
  /// again until something else, or nothing, was told to run.
  virtual bool IsFinished() const = 0;

  /// What the last motion failed with, or nullptr. Its motors were stopped, and
  /// it isn't started again until something else, or nothing, was told to run.
  virtual std::exception_ptr Failure() const = 0;

  /// The names of the robot's other commands that started while a motion ran
  /// here, since the subsystems were taken.
  virtual const std::vector<std::string>& Others() const = 0;

  /// Stops, and gives the subsystems back to the robot's own commands. Does
  /// nothing if it has none.
  virtual void Release() = 0;
};

/// Something that runs motors, in one command framework.
class MotionSource {
 public:
  virtual ~MotionSource() = default;

  /// Makes the owner for motions of this kind. It has none yet. The name is the
  /// step's or page's, for messages and the framework's own lists.
  virtual std::unique_ptr<MotorOwner> NewOwner(std::string_view name) = 0;
};

/**
 * How to make a Motion of a framework's commands. CommandsV2.hpp has it for
 * WPILib's. There's nothing here, so that a project without commands has
 * nothing missing.
 */
template <typename T>
struct MotionFrom;

/**
 * Something that runs motors, for Checklist::Run or Page::Control. A command is
 * one by itself, with CommandsV2.hpp included:
 *
 * @code
 * page.Control("Spin", shooter.SpinAt(2000), a, 60_s);
 * @endcode
 *
 * Ending the command must stop the motors. Its subsystems are owned while the
 * step or page is up. Name any others that must stay still too:
 * Motion(shooter.SpinAt(2000), &intake, &arm). The rest go on as your robot
 * code has it, with their default commands.
 */
class Motion {
 public:
  template <typename T, typename... Subsystems>
    requires requires(T&& command, Subsystems*... alsoOwn) {
      MotionFrom<T>::Make(std::forward<T>(command), alsoOwn...);
    }
  // NOLINTNEXTLINE(google-explicit-constructor)
  Motion(T&& command, Subsystems*... alsoOwn)
      : m_source{MotionFrom<T>::Make(std::forward<T>(command), alsoOwn...)} {}

  explicit Motion(std::shared_ptr<MotionSource> source)
      : m_source{std::move(source)} {}

  const std::shared_ptr<MotionSource>& Source() const { return m_source; }

 private:
  std::shared_ptr<MotionSource> m_source;
};

namespace detail {
/// What one of the robot's own functions threw, in words.
std::string Words(std::exception_ptr error);
}  // namespace detail

}  // namespace raptaboard
