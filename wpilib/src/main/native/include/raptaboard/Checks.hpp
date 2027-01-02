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

struct TriggeredOptions {
  /// The title of its light.
  std::string title = "Sensor";
  /// What the light says when it's triggered, and when it isn't.
  std::string on = "triggered";
  std::string off = "released";
  /// Tells the operator to trigger it.
  std::string trigger = "Trigger the sensor";
};

/**
 * Passes once a sensor is triggered: a switch, a beam, a Hall effect sensor, or
 * any other that's true or false.
 *
 * It makes no difference which way round it reads, normally open or normally
 * closed: what it reads when the step opens is released, and the other is
 * triggered. So it has to be released when the step opens; StartFromCleared
 * sees to that.
 *
 * @param signal reads the sensor
 * @param options what's different from usual
 */
Check Triggered(std::function<bool()> signal,
                const TriggeredOptions& options = {});

struct TriggeredForOptions {
  /// The title of its light.
  std::string title = "Sensor";
  /// What the light says when it's triggered, and when it isn't.
  std::string on = "triggered";
  std::string off = "released";
  /// Tells the operator to trigger it, and to keep it that way.
  std::string trigger = "Trigger the sensor";
  std::string hold = "Keep it triggered";
};

/**
 * Passes once a sensor has been triggered for a while without a break. Like
 * Triggered, it reads either way round.
 *
 * @param signal reads the sensor
 * @param time how long
 * @param options what's different from usual
 */
Check TriggeredFor(std::function<bool()> signal, wpi::units::second_t time,
                   const TriggeredForOptions& options = {});

struct TriggeredAndReleasedOptions {
  /// For one person alone: the step's question comes after the sensor is
  /// released, with what was seen.
  bool sticky = false;
  /// The title of its light.
  std::string title = "Sensor";
  /// What the light says when it's triggered, and when it isn't.
  std::string on = "triggered";
  std::string off = "released";
  /// Tells the operator to trigger it, to keep it that way while they answer,
  /// and to release it.
  std::string trigger = "Trigger the sensor";
  std::string hold = "Keep it triggered";
  std::string release = "Now release it";
};

/**
 * Passes once a sensor is triggered and then released again. Like Triggered, it
 * reads either way round.
 *
 * The step's question is asked while it's still triggered, so one person keeps
 * it there and the other answers. It doesn't judge how steady the signal is:
 * add NoFlicker for that.
 *
 * @param signal reads the sensor
 * @param options what's different from usual
 */
Check TriggeredAndReleased(std::function<bool()> signal,
                           const TriggeredAndReleasedOptions& options = {});

struct StickyOptions {
  /// For one person alone: the step's question comes after the sensor is
  /// released, with what was seen.
  bool sticky = false;
};

/**
 * TriggeredAndReleased in the words of a beam break sensor: a hand comes and
 * goes.
 *
 * @param signal reads the sensor, either way round; the beam has to be clear
 * when the step opens
 * @param options what's different from usual
 */
Check BeamBreak(std::function<bool()> signal,
                const StickyOptions& options = {});

/**
 * TriggeredAndReleased in the words of a switch that's pressed by hand.
 *
 * @param signal reads the switch, normally open or normally closed; nobody may
 * press it when the step opens
 * @param options what's different from usual
 */
Check Pressed(std::function<bool()> signal, const StickyOptions& options = {});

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
 * Fails if a sensor changes while someone moves its wires, and nobody triggers
 * it. They say when they're done. It works on a switch that's closed meanwhile,
 * as a broken wire opens it. An open one reads the same with a broken wire.
 *
 * The same as WatchUntilDone({NoChange(...)}), with a light. The step needs an
 * ask.
 *
 * @param signal reads the sensor, either way round
 */
Check SensorWiring(std::function<bool()> signal);

// The parts to build your own from. Nothing here is judged unless you ask.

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
 * A signal may not change from what it read when the step opened, whichever
 * that is. It counts how often it does, and for how long.
 *
 * @param signal reads it
 * @param name what it's called in the message
 */
Guard NoChange(std::function<bool()> signal,
               std::string_view name = "The signal");

/**
 * A signal that should be true may not go false, such as whether a device
 * answers. It counts how often it does, and for how long. Unlike NoChange, it's
 * also wrong if it's false when the step opens.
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
 * Has the operator clear the sensor, or whatever else is in the way, before a
 * check begins. Triggered and the like take what a sensor reads at first for
 * released. This makes sure that it is.
 *
 * @param check begins once it's cleared
 * @param cleared says whether it is: true when nothing triggers the sensor
 * @param message tells the operator what to do until then
 */
Check StartFromCleared(const Check& check, std::function<bool()> cleared,
                       std::string_view message = "Clear the sensor first");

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
