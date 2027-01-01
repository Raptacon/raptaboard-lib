#pragma once

#include <concepts>
#include <memory>
#include <optional>
#include <string>

#include <wpi/driverstation/Gamepad.hpp>

namespace raptaboard {

namespace detail {
struct Access;
struct ButtonData;
}  // namespace detail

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

/// What a controller button can have.
struct ControllerButtonOptions {
  /// Who has the controller, such as "driver". Left out, it's called by its
  /// number.
  std::string name{};
  /// What's printed on the button, if it isn't an Xbox controller's.
  std::optional<std::string> label{};
};

/**
 * The button a person holds to let a checklist's step, or a page, run motors.
 *
 * It goes the way driving does, from the Driver Station to the robot, so a
 * dashboard that freezes can't keep a motor running.
 *
 * @code
 * const ControllerButton a{driver, Button::FACE_DOWN, {.name = "driver"}};
 * @endcode
 */
class ControllerButton {
 public:
  /**
   * @param controller its number, or one of WPILib's controllers
   * @param button the button: FACE_DOWN is A on an Xbox controller
   * @param options what's different from usual
   */
  ControllerButton(const Controller& controller, Button button,
                   const ControllerButtonOptions& options = {});

 private:
  friend struct detail::Access;
  std::shared_ptr<const detail::ButtonData> m_data;
};

}  // namespace raptaboard
