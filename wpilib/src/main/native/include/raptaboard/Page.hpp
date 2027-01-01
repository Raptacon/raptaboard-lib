#pragma once

#include <concepts>
#include <filesystem>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include <wpi/driverstation/Gamepad.hpp>

#include "raptaboard/Widgets.hpp"

namespace raptaboard {

/// WPILib's names for a controller's buttons, by their place.
using Button = wpi::Gamepad::Button;
/// WPILib's names for a controller's sticks and triggers.
using Axis = wpi::Gamepad::Axis;

/**
 * Which controller: its number in the Driver Station, or any of WPILib's
 * controller objects, such as a Gamepad, XboxController or CommandGamepad.
 */
class Controller {
 public:
  // NOLINTNEXTLINE(google-explicit-constructor)
  Controller(int port);

  template <typename T>
    requires requires(T& controller) {
      { controller.GetHID().GetHID().GetPort() } -> std::same_as<int>;
    }
  // NOLINTNEXTLINE(google-explicit-constructor)
  Controller(T& controller)
      : Controller{controller.GetHID().GetHID().GetPort()} {}

  int Port() const { return m_port; }

 private:
  int m_port;
};

/// What a button does when it's pressed.
enum class How {
  /// Something happens once.
  PRESS,
  /// It goes on for as long as the button is held.
  HOLD,
  /// One press starts it, and the next stops it.
  TOGGLE,
  /// A stick.
  MOVE
};

/// What a hint can have.
struct HintOptions {
  /// Usually HOLD for a trigger, MOVE for a stick, and PRESS for a button.
  std::optional<How> how{};
  /// Who has the controller, such as "driver".
  std::string name{};
  /// What's printed on the button, if it isn't an Xbox controller's.
  std::optional<std::string> label{};
};

namespace detail {
struct PageData;
}  // namespace detail

/**
 * A tab of the dashboard, described by the robot. Make one, fill it, and give
 * it to Raptaboard::Add. Copies are the same page, as with a pointer.
 */
class Page {
 public:
  /**
   * @param id small letters, digits and "-", such as "flywheel"
   * @param title the tab's name
   */
  Page(std::string_view id, std::string_view title);

  /**
   * Reads a page from a layout file of raptaboard's.
   *
   * @param path the file
   * @param id the page's id
   * @param tab which tab, if the file has more than one
   */
  static Page FromFile(const std::filesystem::path& path, std::string_view id,
                       std::string_view tab = "");

  const std::string& Id() const;
  const std::string& Title() const;

  /**
   * Puts widgets side by side, below all that's there. One with a place of its
   * own goes there instead.
   */
  void Row(const std::vector<Widget>& widgets);

  /// The same: page.Row(Graph(speed), Gauge(speed, 0, 6000)).
  template <std::convertible_to<Widget>... W>
  void Row(const W&... widgets) {
    Row(std::vector<Widget>{widgets...});
  }

  /**
   * Keys on a Stream Deck while this page is open, arranged for every model
   * from left to right.
   */
  void Deck(const std::vector<Keys>& keys);

  /// The same: page.Deck(Step(SETPOINT, 100), Step(SETPOINT, -100)).
  template <std::convertible_to<Keys>... K>
  void Deck(const K&... keys) {
    Deck(std::vector<Keys>{keys...});
  }

  /// Keys for one model: "mk2", "mini", "xl" or "neo".
  void DeckFor(std::string_view model, const std::vector<Keys>& keys);

  template <std::convertible_to<Keys>... K>
  void DeckFor(std::string_view model, const K&... keys) {
    DeckFor(model, std::vector<Keys>{keys...});
  }

  /**
   * Says what a button of the robot's own does, above the page. It changes
   * nothing: robot code has bound the button already.
   *
   * @param title what it does, such as "Run the intake"
   * @param button the button
   * @param controller its number, or one of WPILib's controllers
   * @param options what's different from usual
   */
  void Hint(std::string_view title, Button button, const Controller& controller,
            const HintOptions& options = {});

  /// The same for a stick or a trigger.
  void Hint(std::string_view title, Axis axis, const Controller& controller,
            const HintOptions& options = {});

  /// Writes a layout file that raptaboard can open.
  void Save(const std::filesystem::path& path) const;

  /// Whether both are the same page, not only alike.
  friend bool operator==(const Page&, const Page&) = default;

 private:
  friend struct detail::Access;
  std::shared_ptr<detail::PageData> m_data;
};

}  // namespace raptaboard
