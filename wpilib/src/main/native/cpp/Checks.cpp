#include "raptaboard/Checks.hpp"

#include <cmath>
#include <deque>
#include <format>
#include <limits>
#include <memory>
#include <optional>
#include <stdexcept>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include <wpi/math/filter/Debouncer.hpp>
#include <wpi/system/RobotController.hpp>

#include "Internal.hpp"

namespace raptaboard {

using detail::Access;
using detail::AmountText;
using detail::Join;
using detail::NumberText;
using detail::SecondsText;

Progress Progress::Waiting(std::string_view message) {
  Progress progress;
  progress.m_message = message;
  return progress;
}

Progress Progress::Ask(std::string_view message) {
  auto progress = Waiting(message);
  progress.m_kind = Kind::ASKING;
  return progress;
}

Progress Progress::Pass(std::string_view measured) {
  Progress progress;
  progress.m_kind = Kind::DONE;
  progress.m_passed = true;
  progress.m_measured = measured;
  return progress;
}

Progress Progress::Fail(std::string_view measured, std::string_view reason) {
  auto progress = Pass(measured);
  progress.m_passed = false;
  progress.m_reason = reason;
  return progress;
}

Reading Reading::Number(std::string_view title, std::function<double()> read,
                        std::string_view unit) {
  Reading reading;
  reading.m_title = title;
  reading.m_unit = unit;
  reading.m_number = std::move(read);
  return reading;
}

Reading Reading::Light(std::string_view title, std::function<bool()> read,
                       std::string_view on, std::string_view off) {
  Reading reading;
  reading.m_title = title;
  reading.m_on = on;
  reading.m_off = off;
  reading.m_light = std::move(read);
  return reading;
}

Check::Check(std::function<Try()> begin, std::optional<Reading> reading)
    : m_begin{std::move(begin)}, m_reading{std::move(reading)} {}

Check Within(std::function<double()> value, double target, double tolerance,
             const WithinOptions& options) {
  auto begin = [=] {
    std::optional<wpi::units::second_t> since;
    return [=](const Look& look) mutable {
      double reading = value();
      // A reading that isn't a number (NaN) is never close.
      if (!(std::abs(reading - target) <= tolerance)) {
        since.reset();
      } else if (!since) {
        since = look.now;
      }
      auto measured = AmountText(reading, options.unit);
      if (since && look.now - *since >= options.forTime) {
        return Progress::Pass(std::format("{} for {} s", measured,
                                          SecondsText(look.now - *since)));
      }
      return look.last
                 ? Progress::Fail(
                       measured,
                       std::format("It has to stay within {} of {}",
                                   NumberText(tolerance), NumberText(target)))
                 : Progress::Waiting("Waiting for " +
                                     AmountText(target, options.unit));
    };
  };
  return Check{begin, Reading::Number("Now", value, options.unit)};
}

Check Moved(std::function<double()> position, double atLeast,
            const MovedOptions& options) {
  // Where the newest try began.
  auto start =
      std::make_shared<double>(std::numeric_limits<double>::quiet_NaN());
  auto begin = [=] {
    *start = position();
    return [=](const Look& look) {
      double distance = std::abs(position() - *start);
      auto measured = "moved " + AmountText(distance, options.unit);
      // A reading that isn't a number (NaN) never passes.
      if (distance >= atLeast) {
        return Progress::Pass(measured);
      }
      auto needed = AmountText(atLeast, options.unit);
      return look.last ? Progress::Fail(measured, "It has to move " + needed)
                       : Progress::Waiting("Move it at least " + needed);
    };
  };
  // From where the step began, so it shows how much is left to go.
  auto moved = [=] {
    return std::isnan(*start) ? 0 : std::abs(position() - *start);
  };
  return Check{begin, Reading::Number("Moved", moved, options.unit)};
}

Check ThroughRange(std::function<double()> position, double low, double high,
                   const ThroughRangeOptions& options) {
  if (!(low < high)) {
    throw std::invalid_argument(
        std::format("ThroughRange goes from low to high, not from {} to {}.",
                    NumberText(low), NumberText(high)));
  }
  auto begin = [=] {
    double lowest = std::numeric_limits<double>::infinity();
    double highest = -lowest;
    return [=](const Look& look) mutable {
      double reading = position();
      // A reading that isn't a number (NaN) is neither.
      if (reading < lowest) {
        lowest = reading;
      }
      if (reading > highest) {
        highest = reading;
      }
      auto seen = lowest > highest ? "no reading"
                                   : AmountText(lowest, options.unit) + " to " +
                                         AmountText(highest, options.unit);
      std::vector<std::string> left;
      if (lowest > low) {
        left.push_back(AmountText(low, options.unit));
      }
      if (highest < high) {
        left.push_back(AmountText(high, options.unit));
      }
      if (left.empty()) {
        return Progress::Pass(seen);
      }
      auto ends = Join(left, " and ");
      return look.last ? Progress::Fail(seen, "It has to reach " + ends)
                       : Progress::Waiting(std::format(
                             "Move it to {}. So far: {}", ends, seen));
    };
  };
  return Check{begin, Reading::Number("Now", position, options.unit)};
}

Check Seen(std::function<bool()> condition, const SeenOptions& options) {
  return Check{[=] {
    return [=](const Look&) {
      return condition()
                 ? Progress::Pass(options.measured ? options.measured() : "")
                 : Progress::Waiting(options.message);
    };
  }};
}

namespace {

/// What a sensor that goes on and off is called, and what to do with it.
struct SensorWords {
  std::string title;
  std::string on;
  std::string off;
  std::string turnOn;
  std::string keepOn;
  std::string turnOff;
};

/// One try of a sensor that has to go on and off again.
class OnThenOff {
 public:
  OnThenOff(std::function<bool()> read, SensorWords words, bool isSticky)
      : m_read{std::move(read)},
        m_words{std::move(words)},
        m_isSticky{isSticky} {}

  Progress operator()(const Look& look) {
    if (m_part == Part::SEEN) {
      return WhatItSaw(look);
    }
    bool isOn = m_read();
    if (isOn && !m_wasOn && m_part != Part::TURN_OFF) {
      m_began = look.now;
    }
    m_wasOn = isOn;
    if (m_part == Part::START) {
      if (isOn) {
        // Stuck on, which a cut wire can look like.
        return Progress::Fail(
            m_words.on + " from the start",
            std::format("It read {} before anyone touched it", m_words.on));
      }
      m_part = Part::TURN_ON;
    }

    // One part can end and the next begin in the same look.
    if (m_part == Part::TURN_ON) {
      if (!isOn) {
        return look.last ? Progress::Fail("stayed " + m_words.off,
                                          "It never read " + m_words.on)
                         : Progress::Waiting(m_words.turnOn);
      }
      m_part = Part::ANSWER;
    }
    if (m_part == Part::ANSWER) {
      // Asked with it still on, unless it's sticky.
      if (!m_isSticky && !look.answered) {
        return isOn ? Progress::Ask(m_words.keepOn)
                    : Progress::Waiting(m_words.turnOn);
      }
      m_part = Part::TURN_OFF;
    }
    if (isOn) {
      return look.last ? Progress::Fail("stayed " + m_words.on,
                                        "It never went back to " + m_words.off)
                       : Progress::Waiting(m_words.turnOff);
    }
    m_measured = std::format("{} for {} s, then {}", m_words.on,
                             SecondsText(look.now - m_began), m_words.off);
    m_part = Part::SEEN;
    return WhatItSaw(look);
  }

 private:
  enum class Part { START, TURN_ON, ANSWER, TURN_OFF, SEEN };

  Progress WhatItSaw(const Look& look) const {
    return look.answered ? Progress::Pass(m_measured)
                         : Progress::Ask("Seen: " + m_measured);
  }

  std::function<bool()> m_read;
  SensorWords m_words;
  bool m_isSticky;
  Part m_part = Part::START;
  bool m_wasOn = false;
  wpi::units::second_t m_began{0};
  std::string m_measured;
};

Check OnThenOffCheck(std::function<bool()> read, const SensorWords& words,
                     const OnThenOffOptions& options) {
  return Check{[=] { return OnThenOff{read, words, options.sticky}; },
               Reading::Light(words.title, read, words.on, words.off)};
}

}  // namespace

Check BeamBreak(std::function<bool()> broken, const OnThenOffOptions& options) {
  return OnThenOffCheck(std::move(broken),
                        {"Beam", "broken", "clear", "Block the beam",
                         "Keep the beam blocked", "Now take your hand out"},
                        options);
}

Check Pressed(std::function<bool()> isPressed,
              const OnThenOffOptions& options) {
  return OnThenOffCheck(std::move(isPressed),
                        {"Switch", "pressed", "released", "Press the switch",
                         "Keep the switch pressed", "Now let go of the switch"},
                        options);
}

namespace {

using GuardLook = std::function<std::string(wpi::units::second_t)>;

std::function<bool()> Filtered(std::function<bool()> signal,
                               wpi::units::second_t time,
                               wpi::math::Debouncer::DebounceType type) {
  // Shared, as the check and its widget each have a copy of the signal.
  auto filter = std::make_shared<wpi::math::Debouncer>(time, type);
  return [=] { return filter->Calculate(signal()); };
}

/// How much a count went up in all. Going down doesn't take anything off.
class Rise {
 public:
  explicit Rise(double first) : m_last{first} {}

  double Add(double count) {
    if (count > m_last) {
      m_total += count - m_last;
    }
    if (!std::isnan(count)) {
      m_last = count;
    }
    return m_total;
  }

 private:
  double m_last;
  double m_total = 0;
};

/// What went wrong on one bus.
class BusRise {
 public:
  explicit BusRise(wpi::CANPort bus)
      : BusRise{bus, detail::CanCountsSource()(bus)} {}

  std::string Look() {
    auto counts = detail::CanCountsSource()(m_bus);
    double errors =
        m_receive.Add(counts.receive) + m_transmit.Add(counts.transmit);
    double off = m_off.Add(counts.off);
    std::vector<std::string> parts;
    if (errors > 0) {
      parts.push_back("error count up " + NumberText(errors));
    }
    if (off > 0) {
      parts.push_back("shut itself off " + NumberText(off) + "×");
    }
    return parts.empty() ? "" : Name() + ": " + Join(parts, ", ");
  }

 private:
  BusRise(wpi::CANPort bus, const detail::CanCounts& first)
      : m_bus{bus},
        m_receive{static_cast<double>(first.receive)},
        m_transmit{static_cast<double>(first.transmit)},
        m_off{static_cast<double>(first.off)} {}

  /// As in WPILib's code: CAN_S0 to CAN_S4, then CAN_D0 and on.
  std::string Name() const {
    constexpr int FIRST_D = static_cast<int>(wpi::CANPort::CAN_D0);
    int number = static_cast<int>(m_bus);
    return number < FIRST_D ? std::format("CAN_S{}", number)
                            : std::format("CAN_D{}", number - FIRST_D);
  }

  wpi::CANPort m_bus;
  Rise m_receive;
  Rise m_transmit;
  Rise m_off;
};

std::vector<GuardLook> Begin(const std::vector<Guard>& guards) {
  std::vector<GuardLook> looks;
  for (const auto& guard : guards) {
    looks.push_back(guard());
  }
  return looks;
}

void NeedGuards(std::string_view name, const std::vector<Guard>& guards) {
  if (guards.empty()) {
    throw std::invalid_argument(
        std::format("{} needs a guard, such as NoFlicker(...).", name));
  }
}

/// Those that aren't empty.
std::string JoinTexts(const std::vector<std::string>& texts) {
  std::vector<std::string> some;
  for (const auto& text : texts) {
    if (!text.empty()) {
      some.push_back(text);
    }
  }
  return Join(some, "; ");
}

}  // namespace

std::function<bool()> OnFor(std::function<bool()> signal,
                            wpi::units::second_t time) {
  return Filtered(std::move(signal), time, wpi::math::Debouncer::RISING);
}

std::function<bool()> Debounced(std::function<bool()> signal,
                                wpi::units::second_t time) {
  return Filtered(std::move(signal), time, wpi::math::Debouncer::BOTH);
}

Guard NoFlicker(std::function<bool()> signal, int changes,
                wpi::units::second_t within) {
  auto when = NumberText(within.value()) + " s";
  if (changes < 2 || !(within > 0_s)) {
    throw std::invalid_argument(std::format(
        "NoFlicker needs 2 or more changes in more than 0 s, not {} in {}.",
        changes, when));
  }
  return [=] {
    std::deque<wpi::units::second_t> times;
    bool wasOn = signal();
    return [=](wpi::units::second_t now) mutable -> std::string {
      if (signal() == wasOn) {
        return "";
      }
      wasOn = !wasOn;
      times.push_back(now);
      if (times.size() > static_cast<size_t>(changes)) {
        times.pop_front();
      }
      // Not exactly, as times are sums of loops.
      return times.size() == static_cast<size_t>(changes) &&
                     now - times.front() <= within + 1_us
                 ? std::format("The signal flickers: {} changes in {}", changes,
                               when)
                 : "";
    };
  };
}

Guard NoDropouts(std::function<bool()> signal, std::string_view name) {
  return [signal = std::move(signal), name = std::string{name}] {
    int count = 0;
    wpi::units::second_t longest{0};
    std::optional<wpi::units::second_t> since;
    return [=](wpi::units::second_t now) mutable -> std::string {
      if (since) {
        longest = wpi::units::math::max(longest, now - *since);
      }
      if (signal()) {
        since.reset();
      } else if (!since) {
        ++count;
        since = now;
      }
      return count == 0 ? ""
                        : std::format("{} dropped out {}×, longest {}", name,
                                      count, AmountText(longest.value(), "s"));
    };
  };
}

Guard NoIncrease(std::string_view name, std::function<double()> count) {
  return [count = std::move(count), name = std::string{name}] {
    Rise rise{count()};
    return [=](wpi::units::second_t) mutable -> std::string {
      double total = rise.Add(count());
      return total > 0 ? name + ": up " + NumberText(total) : "";
    };
  };
}

Guard NoCanErrors(const std::vector<wpi::CANPort>& buses) {
  if (buses.empty()) {
    throw std::invalid_argument(
        "NoCanErrors needs a bus, such as wpi::CANPort::CAN_S0.");
  }
  return [=] {
    std::vector<BusRise> rises;
    for (auto bus : buses) {
      rises.emplace_back(bus);
    }
    return [=](wpi::units::second_t) mutable {
      std::vector<std::string> wrong;
      for (auto& rise : rises) {
        wrong.push_back(rise.Look());
      }
      return JoinTexts(wrong);
    };
  };
}

Check CheckWhile(const Check& check, const std::vector<Guard>& guards) {
  NeedGuards("CheckWhile", guards);
  auto begin = [=] {
    return [looks = Begin(guards),
            checking = Access::Begin(check)()](const Look& look) {
      std::vector<std::string> wrong;
      for (const auto& each : looks) {
        wrong.push_back(each(look.now));
      }
      auto all = JoinTexts(wrong);
      return all.empty() ? checking(look) : Progress::Fail("", all);
    };
  };
  const auto* reading = Access::GetReading(check);
  return Access::WithNeedsAsk(
      Check{begin, reading ? std::optional{*reading} : std::nullopt},
      Access::NeedsAsk(check));
}

Check WatchUntilDone(const std::vector<Guard>& guards) {
  NeedGuards("WatchUntilDone", guards);
  auto begin = [=] {
    std::optional<wpi::units::second_t> began;
    return [=, looks = Begin(guards),
            wrong = std::vector<std::string>(guards.size())](
               const Look& look) mutable {
      if (!began) {
        began = look.now;
      }
      for (size_t i = 0; i < looks.size(); ++i) {
        // What one saw stays, even if it has nothing to say now.
        if (auto text = looks[i](look.now); !text.empty()) {
          wrong[i] = text;
        }
      }
      auto all = JoinTexts(wrong);
      if (!look.answered) {
        return Progress::Ask(all.empty() ? "No problems so far" : all);
      }
      return all.empty()
                 ? Progress::Pass(std::format("no problems in {} s",
                                              SecondsText(look.now - *began)))
                 : Progress::Fail("", all);
    };
  };
  return Access::WithNeedsAsk(Check{begin}, true);
}

Check CanWiring(const std::vector<wpi::CANPort>& buses) {
  return WatchUntilDone({NoCanErrors(buses)});
}

Check SensorWiring(std::function<bool()> signal) {
  auto watch = WatchUntilDone({NoDropouts(signal, "The sensor")});
  return Access::WithNeedsAsk(
      Check{Access::Begin(watch),
            Reading::Light("Sensor", signal, "on", "off")},
      true);
}

namespace detail {

CanCounts ReadCanCounts(wpi::CANPort bus) {
  auto status = wpi::RobotController::GetCANStatus(bus);
  return {status.receiveErrorCount, status.transmitErrorCount,
          status.busOffCount};
}

std::function<CanCounts(wpi::CANPort)>& CanCountsSource() {
  static std::function<CanCounts(wpi::CANPort)> source = ReadCanCounts;
  return source;
}

std::string Access::Amount(const Reading& reading) {
  return reading.m_number ? AmountText(reading.m_number(), reading.m_unit) : "";
}

Widget Access::ToWidget(const Reading& reading, const std::string& topic) {
  WidgetOptions options{.title = reading.m_title, .size = {2, 1}};
  if (reading.m_number) {
    options.settings = {{"font_size", 32.0}};
    return reading.m_unit.empty()
               ? raptaboard::Number(topic, 2, options)
               : raptaboard::Number(topic, 2, reading.m_unit, options);
  }
  // Neither green nor red: whether broken is right depends on the step.
  options.settings = {{"show_text", true},
                      {"true_text", reading.m_on},
                      {"false_text", reading.m_off},
                      {"true_color", "#FFB300"},
                      {"false_color", "#424242"},
                      {"true_text_color", "#000000"},
                      {"false_text_color", "#FFFFFF"},
                      {"font_size", 32.0}};
  return raptaboard::Light(topic, options);
}

}  // namespace detail

}  // namespace raptaboard
