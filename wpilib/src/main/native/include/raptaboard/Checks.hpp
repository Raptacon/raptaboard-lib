#pragma once

#include <functional>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include <wpi/hardware/bus/CANPort.hpp>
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
  // It goes on until the operator answers, so its step has to have a question.
  bool m_needsAsk = false;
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

struct ThroughRangeOptions {
  /// For the message and the log, such as "°".
  std::string unit{};
};

/**
 * Passes once a position has been to both ends of its range, in either order.
 * For an arm or elevator moved by hand. The step says how far it got so far, so
 * one that sticks shows, and so does a sensor that counts the wrong way.
 *
 * An encoder that counts from where it was switched on has to be zeroed first;
 * Moved doesn't need that.
 *
 * Throws std::invalid_argument if low isn't below high.
 *
 * @param position reads the position, from any encoder
 * @param low the low end, a little inside the real one
 * @param high the high end
 * @param options what's different from usual
 */
Check ThroughRange(std::function<double()> position, double low, double high,
                   const ThroughRangeOptions& options = {});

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
 * there and the other answers. It doesn't judge how steady the signal is: add
 * NoFlicker for that.
 *
 * @param broken reads the sensor: true while the beam is blocked
 * @param options what's different from usual
 */
Check BeamBreak(std::function<bool()> broken,
                const OnThenOffOptions& options = {});

/// Passes when a limit switch is pressed and let go. It works like BeamBreak.
Check Pressed(std::function<bool()> isPressed,
              const OnThenOffOptions& options = {});

/**
 * Fails on any new error on the CAN buses while someone moves the wires. They
 * say when they're done. The same as WatchUntilDone({NoCanErrors(...)}). The
 * step needs an ask.
 *
 * Throws std::invalid_argument without a bus.
 *
 * @param buses the buses, such as wpi::CANPort::CAN_S0
 */
Check CanWiring(const std::vector<wpi::CANPort>& buses);

/**
 * Fails if a sensor that should stay on goes off while someone moves its wires.
 * They say when they're done. For a sensor that reads on with nobody touching
 * it, such as a normally closed switch. The same as
 * WatchUntilDone({NoDropouts(...)}), with a light. The step needs an ask.
 *
 * @param signal reads the sensor: true while nobody touches it
 */
Check SensorWiring(std::function<bool()> signal);

// The parts to build your own from. Nothing here is judged unless you ask.

/// A signal that's on only after it has been on for a while without a break.
/// It's off at once.
std::function<bool()> OnFor(std::function<bool()> signal,
                            wpi::units::second_t time);

/// A signal that changes only once it has kept its new value for a while, both
/// ways.
std::function<bool()> Debounced(std::function<bool()> signal,
                                wpi::units::second_t time);

/**
 * What must not happen while a check goes on. It's called each time the step
 * opens, and gives back a function that looks once per loop: it takes the time,
 * and returns what's wrong, or nothing.
 */
using Guard = std::function<std::function<std::string(wpi::units::second_t)>()>;

/**
 * Nothing may change this often, as a loose wire does. Give it the sensor
 * itself, not a filtered one.
 *
 * Throws std::invalid_argument if changes is less than 2, or within isn't more
 * than 0.
 *
 * @param signal reads the sensor
 * @param changes this many changes, on and off counted separately, is too many
 * @param within in this time
 */
Guard NoFlicker(std::function<bool()> signal, int changes,
                wpi::units::second_t within);

/**
 * A signal that should stay on may not go off. It counts how often it does, and
 * for how long.
 *
 * @param signal reads it: true while all is well
 * @param name what it's called in the message
 */
Guard NoDropouts(std::function<bool()> signal,
                 std::string_view name = "The signal");

/**
 * A count of yours may not go up, such as the errors of a CANivore. What it was
 * when the step opened is fine.
 *
 * @param name what it counts, for the message
 * @param count reads it
 */
Guard NoIncrease(std::string_view name, std::function<double()> count);

/**
 * No CAN bus may have a new error: one in receiving or sending, or shutting
 * itself off. It goes by WPILib's counts for each bus, so it can't say which
 * device or wire it was. Errors from before the step opened don't count.
 *
 * Throws std::invalid_argument without a bus.
 *
 * @param buses the buses, such as wpi::CANPort::CAN_S0
 */
Guard NoCanErrors(const std::vector<wpi::CANPort>& buses);

/**
 * A check that also fails as soon as a guard sees something wrong.
 *
 * Throws std::invalid_argument without a guard.
 *
 * @param check decides when it worked, and brings its widget
 * @param guards what must not happen meanwhile
 */
Check CheckWhile(const Check& check, const std::vector<Guard>& guards);

/**
 * Only watches for trouble, until the operator answers the step's question.
 * What a guard sees is shown at once, and it goes on counting, so the operator
 * can go back and find the spot. Any of it fails the step in the end, even if
 * all is well again. The step needs an ask.
 *
 * Throws std::invalid_argument without a guard.
 *
 * @param guards what must not happen
 */
Check WatchUntilDone(const std::vector<Guard>& guards);

}  // namespace raptaboard
