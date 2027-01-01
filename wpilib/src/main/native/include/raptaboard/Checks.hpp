#pragma once

#include <functional>
#include <optional>
#include <string>
#include <string_view>

#include <wpi/units/time.hpp>

#include "raptaboard/Widgets.hpp"

namespace raptaboard {

/// What a check is told each time it looks.
struct Look {
  /// The time.
  wpi::units::second_t now{0};
  /// The operator said yes to what the check asked.
  bool answered = false;
  /// The step's time is up: this is the last look.
  bool last = false;
};

/// What a check says each time it looks.
class Progress {
 public:
  /// Not yet. The message tells the operator what to do meanwhile.
  static Progress Waiting(std::string_view message);
  /// Asks the step's question now. Look::answered then says when they said yes.
  static Progress Ask(std::string_view message);
  /// It worked. What was measured goes in the log.
  static Progress Pass(std::string_view measured = "");
  /// It didn't.
  static Progress Fail(std::string_view measured, std::string_view reason);

 private:
  friend struct detail::Access;
  enum class Kind { WAITING, ASKING, DONE };
  Kind m_kind = Kind::WAITING;
  std::string m_message;
  bool m_passed = false;
  std::string m_measured;
  std::string m_reason;
};

/// What a check reads, for a widget on its step.
class Reading {
 public:
  static Reading Number(std::string_view title, std::function<double()> read,
                        std::string_view unit = "");
  /// The words are for when it's true and when it's false.
  static Reading Light(std::string_view title, std::function<bool()> read,
                       std::string_view on, std::string_view off);

 private:
  friend struct detail::Access;
  std::string m_title;
  std::string m_on;
  std::string m_off;
  std::string m_unit;
  std::function<double()> m_number;
  std::function<bool()> m_light;
};

/**
 * How the robot decides that a step worked. The functions below make the usual
 * ones. For one of your own, give a function that starts a try, and gives back
 * the function that looks once per loop:
 *
 * <pre>
 * Check warm{[this] {
 *   return [this](const Look& look) {
 *     if (motor.GetTemperature() >= 30) return Progress::Pass();
 *     if (look.last) return Progress::Fail("", "It never warmed up");
 *     return Progress::Waiting("Waiting for the motor to warm up");
 *   };
 * }};
 * </pre>
 */
class Check {
 public:
  using Try = std::function<Progress(const Look&)>;

  explicit Check(std::function<Try()> begin,
                 std::optional<Reading> reading = std::nullopt);

 private:
  friend struct detail::Access;
  std::function<Try()> m_begin;
  std::optional<Reading> m_reading;
};

struct WithinOptions {
  /// How long it has to stay there.
  wpi::units::second_t forTime{0.5};
  /// For the message and the log, such as "rpm".
  std::string unit{};
};

/**
 * Passes once a reading has stayed close to a target.
 *
 * @param value reads the value
 * @param target what it should be
 * @param tolerance how far off it may be, either way
 * @param options what's different from usual
 */
Check Within(std::function<double()> value, double target, double tolerance,
             const WithinOptions& options = {});

struct MovedOptions {
  /// For the message and the log, such as "turns".
  std::string unit{};
};

/**
 * Passes once a position has changed enough, either way, since the step began.
 *
 * @param position reads the position
 * @param atLeast how far it must move, in the position's own units
 * @param options what's different from usual
 */
Check Moved(std::function<double()> position, double atLeast,
            const MovedOptions& options = {});

struct SeenOptions {
  /// What the operator should do meanwhile. Usually the step's title says it.
  std::string message{};
  /// Makes the text for the log, once it's true.
  std::function<std::string()> measured{};
};

/// Passes the first time a function is true.
Check Seen(std::function<bool()> condition, const SeenOptions& options = {});

struct OnThenOffOptions {
  /// For one person alone: the step's question comes after the sensor is off
  /// again, with what was seen.
  bool sticky = false;
};

/**
 * Passes when a beam break sensor sees a hand come and go. The step's question
 * is asked while the beam is still blocked, so one person holds their hand
 * there and the other answers.
 *
 * @param broken reads the sensor: true while the beam is blocked
 * @param options what's different from usual
 */
Check BeamBreak(std::function<bool()> broken,
                const OnThenOffOptions& options = {});

/// Passes when a limit switch is pressed and let go. It works like BeamBreak.
Check Pressed(std::function<bool()> isPressed,
              const OnThenOffOptions& options = {});

}  // namespace raptaboard
