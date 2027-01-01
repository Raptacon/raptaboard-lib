#include "raptaboard/Checks.hpp"

#include <cmath>
#include <deque>
#include <format>
#include <limits>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <utility>

#include "Internal.hpp"

namespace raptaboard {

using detail::AmountText;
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

/// This many changes within a second is a flickering signal, not a hand.
constexpr size_t FLICKER_CHANGES = 6;
/// How long it must stay off again before the check ends. A loose wire doesn't.
constexpr wpi::units::second_t STEADY{0.5};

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
    if (m_part == Part::START) {
      m_isOn = m_read();
      m_since = look.now;
      if (m_isOn) {
        // Stuck on, which a cut wire can look like.
        return Progress::Fail(
            m_words.on + " from the start",
            std::format("It read {} before anyone touched it", m_words.on));
      }
      m_part = Part::TURN_ON;
    } else if (m_part != Part::SEEN && IsFlickering(look.now)) {
      return Progress::Fail(
          std::format("{} changes in a second", FLICKER_CHANGES),
          "The signal flickers: check the wiring");
    }

    // One part can end and the next begin in the same look.
    if (m_part == Part::TURN_ON) {
      if (!m_isOn) {
        return look.last ? Progress::Fail("stayed " + m_words.off,
                                          "It never read " + m_words.on)
                         : Progress::Waiting(m_words.turnOn);
      }
      m_part = Part::ANSWER;
    }
    if (m_part == Part::ANSWER) {
      // Asked with it still on, unless it's sticky.
      if (!m_isSticky && !look.answered) {
        return m_isOn ? Progress::Ask(m_words.keepOn)
                      : Progress::Waiting(m_words.turnOn);
      }
      m_began = m_since;
      m_part = Part::TURN_OFF;
    }
    if (m_part == Part::TURN_OFF) {
      bool isSteady = !m_isOn && look.now - m_since >= STEADY;
      // Off when the time is up is off in time.
      if (!isSteady && !(look.last && !m_isOn)) {
        return look.last
                   ? Progress::Fail("stayed " + m_words.on,
                                    "It never went back to " + m_words.off)
                   : Progress::Waiting(m_words.turnOff);
      }
      auto time = m_isOn ? 0_s : wpi::units::math::max(m_since - m_began, 0_s);
      m_measured = std::format("{} for {} s, then {}", m_words.on,
                               SecondsText(time), m_words.off);
      m_part = Part::SEEN;
    }
    return look.answered ? Progress::Pass(m_measured)
                         : Progress::Ask("Seen: " + m_measured);
  }

 private:
  enum class Part { START, TURN_ON, ANSWER, TURN_OFF, SEEN };

  /// Reads it, and says whether it changes too often.
  bool IsFlickering(wpi::units::second_t now) {
    bool isOn = m_read();
    if (isOn != m_isOn) {
      m_isOn = isOn;
      m_since = now;
      m_changes.push_back(now);
      if (m_changes.size() > FLICKER_CHANGES) {
        m_changes.pop_front();
      }
    }
    return m_changes.size() == FLICKER_CHANGES &&
           m_changes.back() - m_changes.front() <= 1_s;
  }

  std::function<bool()> m_read;
  SensorWords m_words;
  bool m_isSticky;
  Part m_part = Part::START;
  bool m_isOn = false;
  wpi::units::second_t m_since{0};
  wpi::units::second_t m_began{0};
  std::deque<wpi::units::second_t> m_changes;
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

namespace detail {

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
