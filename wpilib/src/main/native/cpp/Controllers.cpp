#include "raptaboard/Controllers.hpp"

#include <cmath>
#include <format>
#include <memory>
#include <string>

#include "Internal.hpp"

namespace raptaboard {

/// A stick or trigger moved less than this isn't in use.
static constexpr double USED_FROM = 0.2;
static constexpr int LAST_PORT = 5;

namespace detail {

ControlPlace PlaceOf(Button button) {
  switch (button) {
    case Button::FACE_DOWN:
      return {"face_down", "A", "press"};
    case Button::FACE_RIGHT:
      return {"face_right", "B", "press"};
    case Button::FACE_LEFT:
      return {"face_left", "X", "press"};
    case Button::FACE_UP:
      return {"face_up", "Y", "press"};
    case Button::LEFT_BUMPER:
      return {"left_bumper", "Left bumper", "press"};
    case Button::RIGHT_BUMPER:
      return {"right_bumper", "Right bumper", "press"};
    case Button::BACK:
      return {"back", "Back", "press"};
    case Button::START:
      return {"start", "Start", "press"};
    case Button::LEFT_STICK:
      return {"left_stick", "Left stick", "press"};
    case Button::RIGHT_STICK:
      return {"right_stick", "Right stick", "press"};
    case Button::DPAD_UP:
      return {"dpad_up", "D-pad up", "press"};
    case Button::DPAD_DOWN:
      return {"dpad_down", "D-pad down", "press"};
    case Button::DPAD_LEFT:
      return {"dpad_left", "D-pad left", "press"};
    case Button::DPAD_RIGHT:
      return {"dpad_right", "D-pad right", "press"};
    default:
      throw PageError(
          std::format("raptaboard can't show the button with number {}.",
                      static_cast<int>(button)));
  }
}

ControlPlace PlaceOf(Axis axis) {
  switch (axis) {
    case Axis::LEFT_X:
    case Axis::LEFT_Y:
      return {"left_stick_move", "Left stick", "move"};
    case Axis::RIGHT_X:
    case Axis::RIGHT_Y:
      return {"right_stick_move", "Right stick", "move"};
    case Axis::LEFT_TRIGGER:
      return {"left_trigger", "Left trigger", "hold"};
    case Axis::RIGHT_TRIGGER:
      return {"right_trigger", "Right trigger", "hold"};
  }
  throw PageError(std::format("raptaboard can't show the axis with number {}.",
                              static_cast<int>(axis)));
}

bool IsInUse(const wpi::Gamepad& pad, Axis axis) {
  switch (axis) {
    case Axis::LEFT_X:
    case Axis::LEFT_Y:
      return std::hypot(pad.GetLeftX(), pad.GetLeftY()) > USED_FROM;
    case Axis::RIGHT_X:
    case Axis::RIGHT_Y:
      return std::hypot(pad.GetRightX(), pad.GetRightY()) > USED_FROM;
    case Axis::LEFT_TRIGGER:
      return pad.GetLeftTrigger() > USED_FROM;
    case Axis::RIGHT_TRIGGER:
      return pad.GetRightTrigger() > USED_FROM;
  }
  return false;
}

std::string ButtonData::Text() const {
  return std::format("{} on {}", label, ControllerText());
}

std::string ButtonData::ControllerText() const {
  return name.empty() ? std::format("controller {}", port)
                      : std::format("the {} controller", name);
}

std::string ButtonData::ToPlugIn() const {
  return name.empty() ? ControllerText()
                      : std::format("{} ({})", ControllerText(), port);
}

json ButtonData::ToJson() const {
  auto shown = json::object("port", port, "button", place, "label", label);
  if (!name.empty()) {
    shown["name"] = name;
  }
  return shown;
}

}  // namespace detail

Controller::Controller(int port) : m_port{port} {
  if (port < 0 || port > LAST_PORT) {
    throw PageError(std::format("Controllers are numbered 0 to {}, not {}.",
                                LAST_PORT, port));
  }
}

ControllerButton::ControllerButton(const Controller& controller, Button button,
                                   const ControllerButtonOptions& options) {
  auto place = detail::PlaceOf(button);
  m_data = std::make_shared<detail::ButtonData>(
      controller.Port(), button, std::string{place.place},
      detail::Strip(options.label.value_or(std::string{place.label})),
      detail::Strip(options.name), wpi::Gamepad{controller.Port()});
}

}  // namespace raptaboard
