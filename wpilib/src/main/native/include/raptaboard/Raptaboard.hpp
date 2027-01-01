#pragma once

#include <concepts>
#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <type_traits>
#include <utility>

#include <wpi/nt/NetworkTableInstance.hpp>
#include <wpi/telemetry/Telemetry.hpp>
#include <wpi/units/time.hpp>
#include <wpi/util/json.hpp>

#include "raptaboard/Checklist.hpp"
#include "raptaboard/Checks.hpp"
#include "raptaboard/Controllers.hpp"
#include "raptaboard/Errors.hpp"
#include "raptaboard/Menus.hpp"
#include "raptaboard/Motion.hpp"
#include "raptaboard/Page.hpp"
#include "raptaboard/Value.hpp"
#include "raptaboard/Widgets.hpp"
#include "raptaboard/elasticlib.h"

namespace raptaboard {

using elastic::Notification;
using elastic::NotificationLevel;

/// What a published value can have.
struct PublishOptions {
  /// For a plain number, such as "rpm". WPILib sends its unit types in SI
  /// units: 20_tps arrives as 125.7 rad/s. For turns, return speed.value().
  std::string unit{};
};

/// Which code the robot has, saved by the build. The example robots'
/// build.gradle makes a source file with one of these, for reports.
struct SavedCode {
  explicit SavedCode(std::string_view code);
};

/**
 * The robot's side of raptaboard. Make one in the robot's class, and call
 * Update() once per loop.
 */
class Raptaboard {
 public:
  /// It finds the code's git commit for reports: in the simulator by itself,
  /// and on a robot if the build saved it (SavedCode).
  Raptaboard();

  /// With your own words for which code this is, such as "v1.2".
  explicit Raptaboard(std::string_view code);

  /**
   * For tests: with NetworkTables and a clock of its own.
   *
   * @param code which code this is, or empty
   * @param nt where everything goes
   * @param clock gives the time
   */
  Raptaboard(std::string_view code, wpi::nt::NetworkTableInstance nt,
             std::function<wpi::units::second_t()> clock);

  ~Raptaboard();
  Raptaboard(Raptaboard&&) noexcept;
  Raptaboard& operator=(Raptaboard&&) noexcept;

  /// Checks a page and sends it. Adding a changed page again updates it.
  void Add(const Page& page);

  /// Checks a checklist and sends it, with the lists and pages it uses.
  void Add(const Checklist& checklist);

  /// Takes a page back, such as when its test ends.
  void Remove(const Page& page);

  /**
   * Sends what a function returns, on every Update(): a number, a boolean,
   * text, or anything that WPILib's Telemetry takes, such as a Pose2d or a unit
   * type.
   *
   * @param name such as "Shooter/speed", which goes under /Telemetry
   * @param read gives the value now
   * @param options what's different from usual
   * @return the value's topic, for widgets
   */
  template <std::invocable F>
  Value Publish(std::string_view name, F read,
                const PublishOptions& options = {}) {
    using T = std::remove_cvref_t<std::invoke_result_t<F&>>;
    static_assert(!std::is_enum_v<T>,
                  "Publish can't send an enum: return text for it instead");
    return AddValue(
        name,
        [read = std::move(read)](std::string_view topic) mutable {
          if constexpr (std::is_arithmetic_v<T> && !std::same_as<T, bool>) {
            // Always a double: a topic keeps its first type, and would drop
            // every decimal after a whole number.
            wpi::telemetry::Log(topic, static_cast<double>(read()));
          } else if constexpr (std::convertible_to<T, std::string_view>) {
            const auto& text = read();
            wpi::telemetry::Log(topic, std::string_view{text});
          } else {
            wpi::telemetry::Log(topic, read());
          }
        },
        std::is_arithmetic_v<T> ? options : PublishOptions{});
  }

  /// A menu, checkbox or label at the top of the window.
  void Menu(std::string_view title, const MenuItem& item);

  void RemoveMenu(std::string_view title);

  /// Shows a page that was added.
  void SelectTab(const Page& page);

  /// Shows a tab by its name, as ElasticLib does.
  void SelectTab(std::string_view tab);

  /// Shows a tab by its place, counted from 0, as ElasticLib does.
  void SelectTab(int tab);

  /// Shows a tab on the Stream Deck, by its name.
  void SelectDeckTab(std::string_view tab);

  /// Shows a message over the dashboard, as ElasticLib does.
  void SendNotification(const Notification& notification);

  /// Suggests a checklist, after a match for example.
  void Offer(const Checklist& checklist);

  /// The page that raptaboard shows now, if it's one of these.
  std::optional<Page> OpenPage() const;

  /// The checklist run so far, with its answers. Empty if there's none.
  const wpi::util::json& Run() const;

  /// Call it once per loop, in RobotPeriodic. If it stops, so do the motors.
  void Update();

 private:
  friend struct detail::Access;
  class Impl;
  explicit Raptaboard(std::unique_ptr<Impl> impl);
  Value AddValue(std::string_view name,
                 std::function<void(std::string_view)> send,
                 const PublishOptions& options);
  std::unique_ptr<Impl> m_impl;
};

}  // namespace raptaboard
