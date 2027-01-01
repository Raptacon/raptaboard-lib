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
}
