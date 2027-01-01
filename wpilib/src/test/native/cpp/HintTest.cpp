#include <functional>
#include <string>

#include <catch2/generators/catch_generators.hpp>
#include <wpi/commands2/button/CommandGamepad.hpp>
#include <wpi/driverstation/Gamepad.hpp>
#include <wpi/simulation/DriverStationSim.hpp>
#include <wpi/simulation/GamepadSim.hpp>

#include "Tables.hpp"

// What the robot's own buttons do, above a page.
// Tests written by Claude.

using namespace raptaboard;

namespace {

class Hints : public Tables {
 public:
  Hints() {
    wpi::sim::DriverStationSim::ResetData();
    wpi::sim::DriverStationSim::SetDsAttached(true);
    PlugIn(true);
  }
  ~Hints() {
    wpi::sim::DriverStationSim::ResetData();
    wpi::sim::DriverStationSim::NotifyNewData();
  }

  void PlugIn(bool isThere) {
    m_pad.SetButtonsAvailable(isThere ? 0x7FFF : 0);
    m_pad.SetAxesAvailable(isThere ? 0x3F : 0);
    m_pad.SetPOVsAvailable(isThere ? 1 : 0);
  }

  json State(Raptaboard& rb) {
    wpi::sim::DriverStationSim::NotifyNewData();
    rb.Update();
    return Read("/raptaboard/PageControls");
  }

  /// A page with one hint, whose control is used now.
  void CheckOnly(const std::function<void(Page&)>& hint,
                 const std::string& place, const std::string& label,
                 const std::string& how) {
    auto rb = MakeRaptaboard();
    Page page{"one", "One"};
    page.Row(Label("X"));
    hint(page);
    rb.Add(page);
    auto shown = ToJson(page).at("controls").at(0);
    CHECK(shown.at("control").get_string() == how);
    CHECK(shown.at("controller").at("button").get_string() == place);
    CHECK(shown.at("controller").at("label").get_string() == label);
    auto open = m_nt.GetStringTopic("/raptaboard/OpenPage").Publish();
    open.Set("one");
    CheckSame(R"({"page": "one", "pressed": [0]})", State(rb));
    // Nothing else on the controller counts.
    for (int i = 0; i < 15; ++i) {
      m_pad.SetButton(static_cast<Button>(i), false);
    }
    for (int i = 0; i < 6; ++i) {
      m_pad.SetAxis(static_cast<Axis>(i), 0);
    }
    CheckSame("{}", State(rb));
  }

  wpi::sim::GamepadSim m_pad{0};
};

Page MyPage() {
  wpi::Gamepad first{0};
  wpi::cmd::CommandGamepad second{1};
  Page page{"mine", "Mine"};
  page.Row(Label("X"));
  page.Hint("Lights", Button::FACE_UP, 0);
  page.Hint("Drive", Axis::LEFT_Y, first);
  page.Hint("Shoot", Axis::RIGHT_TRIGGER, 0);
  page.Hint("Not plugged in", Button::FACE_UP, second, {.how = How::TOGGLE});
  return page;
}

}  // namespace

TEST_CASE("What the dashboard gets of hints") {
  auto hints = ToJson(MyPage()).at("controls");
  CHECK(hints.at(0).at("control").get_string() == "press");
  CHECK(hints.at(1).at("control").get_string() == "move");
  CHECK(hints.at(2).at("control").get_string() == "hold");
  CheckSame(R"({"title": "Not plugged in", "hint": true, "control": "toggle",
                "controller": {"button": "face_up", "label": "Y", "port": 1}})",
            hints.at(3));
}

TEST_CASE_METHOD(Hints, "The hints in use are said only for the open page") {
  auto rb = MakeRaptaboard();
  auto page = MyPage();
  rb.Add(page);
  m_pad.SetFaceUpButton(true);
  CheckSame("{}", State(rb));
  {
    auto open = m_nt.GetStringTopic("/raptaboard/OpenPage").Publish();
    open.Set("mine");
    CheckSame(R"({"page": "mine", "pressed": [0]})", State(rb));
    m_pad.SetFaceUpButton(false);
    m_pad.SetLeftY(0.1);
    CheckSame("{}", State(rb));  // a stick is never quite still
    m_pad.SetLeftY(-0.5);
    m_pad.SetRightTriggerAxis(0.9);
    CheckSame(R"({"page": "mine", "pressed": [1, 2]})", State(rb));
    PlugIn(false);
    CheckSame("{}", State(rb));
    PlugIn(true);
    rb.Remove(page);
    CheckSame("{}", State(rb));
    rb.Add(page);
    CheckSame(R"({"page": "mine", "pressed": [1, 2]})", State(rb));
  }
  CheckSame("{}", State(rb));  // raptaboard has gone
}

TEST_CASE("Mistakes in hints") {
  Page page{"p", "P"};
  MISTAKE("needs a title", page.Hint(" ", Button::FACE_UP, 0));
  MISTAKE("numbered 0 to 5", page.Hint("X", Button::FACE_UP, 6));
  MISTAKE("numbered 0 to 5", page.Hint("X", Axis::LEFT_X, -1));
  MISTAKE("can't show the button", page.Hint("X", Button::GUIDE, 0));
  MISTAKE("can't show the axis", page.Hint("X", static_cast<Axis>(9), 0));
}

TEST_CASE_METHOD(Hints, "Every button has its place and is read") {
  auto [button, place, label] =
      GENERATE(table<Button, std::string, std::string>(
          {{Button::FACE_DOWN, "face_down", "A"},
           {Button::FACE_RIGHT, "face_right", "B"},
           {Button::FACE_LEFT, "face_left", "X"},
           {Button::FACE_UP, "face_up", "Y"},
           {Button::LEFT_BUMPER, "left_bumper", "Left bumper"},
           {Button::RIGHT_BUMPER, "right_bumper", "Right bumper"},
           {Button::BACK, "back", "Back"},
           {Button::START, "start", "Start"},
           {Button::LEFT_STICK, "left_stick", "Left stick"},
           {Button::RIGHT_STICK, "right_stick", "Right stick"},
           {Button::DPAD_UP, "dpad_up", "D-pad up"},
           {Button::DPAD_DOWN, "dpad_down", "D-pad down"},
           {Button::DPAD_LEFT, "dpad_left", "D-pad left"},
           {Button::DPAD_RIGHT, "dpad_right", "D-pad right"}}));
  INFO(place);
  m_pad.SetButton(button, true);
  CheckOnly([&](Page& page) { page.Hint("It", button, 0); }, place, label,
            "press");
}

TEST_CASE_METHOD(Hints, "Every stick and trigger has its place and is read") {
  auto [axis, place, label, how] =
      GENERATE(table<Axis, std::string, std::string, std::string>(
          {{Axis::LEFT_X, "left_stick_move", "Left stick", "move"},
           {Axis::LEFT_Y, "left_stick_move", "Left stick", "move"},
           {Axis::RIGHT_X, "right_stick_move", "Right stick", "move"},
           {Axis::RIGHT_Y, "right_stick_move", "Right stick", "move"},
           {Axis::LEFT_TRIGGER, "left_trigger", "Left trigger", "hold"},
           {Axis::RIGHT_TRIGGER, "right_trigger", "Right trigger", "hold"}}));
  INFO(place);
  m_pad.SetAxis(axis, 0.5);
  CheckOnly([&](Page& page) { page.Hint("It", axis, 0); }, place, label, how);
}

TEST_CASE("A hint's own words") {
  Page page{"p", "P"};
  page.Row(Label("X"));
  auto [how, text] = GENERATE(table<How, std::string>({{How::PRESS, "press"},
                                                       {How::HOLD, "hold"},
                                                       {How::TOGGLE, "toggle"},
                                                       {How::MOVE, "move"}}));
  page.Hint("It", Axis::LEFT_X, 2,
            {.how = how, .name = " operator ", .label = "Joystick"});
  auto hint = ToJson(page).at("controls").at(0);
  CHECK(hint.at("control").get_string() == text);
  CheckSame(R"({"port": 2, "button": "left_stick_move", "label": "Joystick",
                "name": "operator"})",
            hint.at("controller"));
}
