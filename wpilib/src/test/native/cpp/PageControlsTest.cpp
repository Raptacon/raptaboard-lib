#include <limits>
#include <memory>
#include <string>
#include <vector>

#include <catch2/generators/catch_generators.hpp>
#include <wpi/commands2/Commands.hpp>
#include <wpi/commands2/button/CommandGamepad.hpp>
#include <wpi/commands2/button/Trigger.hpp>

#include "MotorTables.hpp"

// A page's controls: what the operator is told, and what is kept off the
// motors.
// Tests written by Claude.

using namespace raptaboard;

static constexpr auto STATE = "/raptaboard/PageControls";
static const std::string READY = "Ready: the buttons work now";
static const std::string LET_GO = "Let go of A on controller 0 first";

static Page MakePage(std::string_view id) {
  Page page{id, "Arm"};
  page.Row(Label("The arm"));
  return page;
}

namespace {

class PageControls : public MotorTables {
 public:
  PageControls() { m_rb = MakeRaptaboard(); }

  /// A page that moves the arm up (A, held) and down (B, a toggle).
  Page Arm() {
    auto page = MakePage("arm");
    page.Control("Up", m_arm.Go("up"), a, 2_s);
    page.Control("Down", m_arm.Go("down"), b, 5_s, {.toggle = true});
    return page;
  }

  /// Adds the page, enables the robot and opens it.
  void Start(const Page& page) {
    m_rb->Add(page);
    SetMode(Mode::UTILITY);
    Open(page.Id());
    Says(STATE, "ready", READY);
  }

  void Open(std::string_view id) {
    m_shown.Set(id);
    Loops(2);
  }

  void Expect(std::string_view motor, std::string_view phase,
              const std::string& message) {
    Motor(motor);
    Says(STATE, phase, message);
  }

  void Motor(std::string_view does) { CHECK(m_arm.m_output == does); }

  Mechanism& m_arm = Make("Arm");
  Mechanism& m_drive = Make("Drive");
  wpi::nt::StringPublisher m_shown =
      m_nt.GetStringTopic("/raptaboard/OpenPage").Publish();
};

/// Motors of some other framework.
class OtherSource : public MotionSource {
  std::unique_ptr<MotorOwner> NewOwner(std::string_view) override {
    return nullptr;
  }
};

}  // namespace

TEST_CASE_METHOD(PageControls, "What the dashboard gets of controls") {
  auto controls = ToJson(Arm()).at("controls");
  CheckSame(R"({"title": "Up", "control": "hold", "limit_s": 2,
                "controller": {"port": 0, "button": "face_down",
                               "label": "A"}})",
            controls.at(0));
  CHECK(controls.at(1).at("control").get_string() == "toggle");
}

TEST_CASE_METHOD(PageControls, "It runs while held") {
  Start(Arm());
  Motor("stopped");  // Its default command is off.
  HoldA(true);
  Expect("up", "running", "Up. Let go of A on controller 0 to stop");
  CHECK(Read(STATE).at("running").get_int() == 0);
  HoldA(false);
  Expect("stopped", "ready", READY);
}

TEST_CASE_METHOD(PageControls, "A toggle control") {
  Start(Arm());
  HoldB(true);
  HoldB(false);
  WaitFor(1_s);
  Expect("down", "running", "Down. Press B on controller 0 to stop");
  HoldB(true);
  Motor("stopped");
}

TEST_CASE_METHOD(PageControls, "One at a time") {
  Start(Arm());
  HoldA(true);
  HoldB(true);
  Motor("up");
  HoldA(false);
  WaitFor(0.2_s);
  // B was pressed while Up ran: it needs a new press.
  Expect("stopped", "blocked", "Let go of B on controller 0 first");
  HoldB(false);
  HoldB(true);
  Motor("down");
}

TEST_CASE_METHOD(PageControls, "The time limit") {
  Start(Arm());
  HoldA(true);
  WaitFor(1.8_s);
  Motor("up");
  WaitFor(0.3_s);
  Expect("stopped", "blocked", "Stopped after 2 s. " + LET_GO);
  HoldA(false);
  Expect("stopped", "ready", "Stopped after 2 s");
  HoldA(true);
  Motor("up");
}

TEST_CASE_METHOD(PageControls, "A command that ends by itself") {
  auto page = MakePage("once");
  page.Control("Up", m_arm.GoFor("up", 5), a, 2_s);
  Start(page);
  HoldA(true);
  Loop();  // A command with two parts takes a loop more.
  Motor("up");
  Loops(10);
  Expect("stopped", "blocked", "Up: done. " + LET_GO);
  HoldA(false);
  HoldA(true);
  Loop();
  Motor("up");
}

TEST_CASE_METHOD(PageControls, "Only the open page") {
  Start(Arm());
  HoldA(true);
  Open("");
  Motor("stopped");
  Loop();
  Motor("default");  // Given back.
  CheckSame("{}", Read(STATE));
  Open("arm");
  Motor("stopped");  // Still held from before: a new press.
  HoldA(false);
  HoldA(true);
  Motor("up");
}

TEST_CASE_METHOD(PageControls, "A page with controls taken back") {
  auto page = Arm();
  Start(page);
  HoldA(true);
  m_rb->Remove(page);
  Loops(3);
  Motor("default");
  page.Control("More", m_arm.Go("more"), {0, Button::FACE_UP}, 1_s);
  m_rb->Add(page);
  Loops(2);
  Motor("stopped");
  HoldA(false);
  HoldA(true);
  Motor("up");
}

TEST_CASE_METHOD(PageControls, "The wrong mode stops it") {
  auto [mode, isEnabled, hasFms, says] =
      GENERATE(table<Mode, bool, bool, std::string>(
          {{Mode::UTILITY, false, false, CLEAR_AND_ENABLE},
           {Mode::TELEOPERATED, true, false, PICK_UTILITY},
           {Mode::UTILITY, true, true, ON_THE_FIELD}}));
  Start(Arm());
  HoldA(true);
  Motor("up");
  SetMode(mode, isEnabled, hasFms);
  Says(STATE, "blocked", says);
  SetMode(Mode::UTILITY);
  Expect("stopped", "blocked", LET_GO);
}

TEST_CASE_METHOD(PageControls, "An unplugged controller stops it") {
  Start(Arm());
  HoldA(true);
  PlugIn(false);
  Loops(2);
  Expect("stopped", "blocked",
         "Its controller was unplugged. Plug in controller 0");
  m_pad.SetFaceDownButton(true);
  PlugIn(true);
  Loops(5);
  Expect("stopped", "blocked", "Its controller was unplugged. " + LET_GO);
}

TEST_CASE_METHOD(PageControls, "Two controllers") {
  auto page = MakePage("two");
  page.Control("Up", m_arm.Go("up"), a, 2_s);
  page.Control("Down", m_arm.Go("down"), {1, Button::FACE_DOWN}, 2_s);
  m_rb->Add(page);
  SetMode(Mode::UTILITY);
  Open("two");
  Says(STATE, "ready", READY + ". Plug in controller 1 for the rest");
  PlugIn(false);
  Loops(2);
  Says(STATE, "blocked", "Plug in controller 0 and controller 1");
}

TEST_CASE_METHOD(PageControls, "Cancel all stops a control") {
  Start(Arm());
  HoldA(true);
  m_scheduler.CancelAll();
  Loops(3);
  Expect("stopped", "blocked", "Something else stopped it. " + LET_GO);
}

TEST_CASE_METHOD(PageControls, "Normal buttons and commands do nothing") {
  auto page = MakePage("more");
  page.Control("Up", Motion(m_arm.Go("up"), &m_drive), a, 2_s);
  wpi::cmd::Trigger{Normal(Button::FACE_DOWN)}.WhileTrue(m_arm.Go("normal"));
  Start(page);
  auto other = m_drive.Go("other");
  m_scheduler.Schedule(other);
  Loops(2);
  CHECK(m_drive.m_output == "stopped");
  HoldA(true);
  Motor("up");
}

TEST_CASE_METHOD(PageControls,
                 "Another command that starts is pointed out on the page") {
  wpi::cmd::Trigger{Normal(Button::FACE_DOWN)}.WhileTrue(m_drive.Go("normal"));
  Start(Arm());
  HoldA(true);
  Loops(2);
  Expect("up", "running",
         "Up. Let go of A on controller 0 to stop. Also started: normal");
}

TEST_CASE_METHOD(PageControls, "With the robot's commands turned off") {
  m_rb->Add(Arm());
  m_scheduler.Disable();
  SetMode(Mode::UTILITY);
  Open("arm");
  HoldA(true);
  Says(STATE, "blocked", "The robot's commands are turned off");
  Motor("nothing");
}

TEST_CASE_METHOD(PageControls, "A checklist's step comes first") {
  Start(Arm());
  Checklist list{"arm", "Arm"};
  list.Run("up", "Arm up", m_arm.Go("step"), a, 5_s,
           {.check = Seen([] { return false; })});
  m_rb->Add(list);
  auto run = m_nt.GetStringTopic("/raptaboard/Checklists/Run")
                 .PublishEx("json", json::object(), {.sendAll = true});
  run.Set(json::object("id", "1", "turn", 1, "path", json::array("arm"), "step",
                       "up", "open", true)
              .to_string());
  Loops(2);
  Says(STATE, "blocked", "The checklist's step has the motors now");
  HoldA(true);
  Motor("step");
  run.Set("{}");
  Loops(6);
  Motor("stopped");  // The page has it back, and A is still down.
  HoldA(false);
  HoldA(true);
  Motor("up");
}

TEST_CASE_METHOD(PageControls, "Hints count after the controls") {
  auto page = Arm();
  page.Hint("Lights", Button::FACE_UP, 0);
  Start(page);
  m_pad.SetFaceUpButton(true);
  Loops(2);
  CHECK(Read(STATE).at("phase").get_string() == "ready");
  CheckSame("[2]", Read(STATE).at("pressed"));
  CHECK(ToJson(page).at("controls").get_array().size() == 3);
}

TEST_CASE_METHOD(PageControls, "A controller with a name") {
  auto page = MakePage("named");
  page.Control("Up", m_arm.Go("up"),
               {0, Button::FACE_DOWN, {.name = "driver", .label = "Cross"}},
               2_s);
  auto shown = ToJson(page);
  CHECK(shown.at("controls").at(0).at("controller").at("name").get_string() ==
        "driver");
  Start(page);
  HoldA(true);
  Expect("up", "running",
         "Up. Let go of Cross on the driver controller to stop");
  PlugIn(false);
  Loops(2);
  Expect("stopped", "blocked",
         "Its controller was unplugged. Plug in the driver controller (0)");
}

TEST_CASE("A button from the robot's own controller") {
  wpi::Gamepad plain{3};
  wpi::cmd::CommandGamepad forCommands{4};
  auto text = [](const ControllerButton& button) {
    return detail::Access::Data(button).Text();
  };
  CHECK(text({plain, Button::FACE_UP}) == "Y on controller 3");
  CHECK(text({forCommands, Button::FACE_UP}) == "Y on controller 4");
}

TEST_CASE_METHOD(PageControls, "A control's command that fails stops tests") {
  int ends = 0;
  auto page = MakePage("bad");
  page.Control("Up", m_arm.Bad(ends), a, 2_s);
  Start(page);
  CHECK_THROWS_WITH(HoldA(true), "no such motor");
  Motor("stopped");
}

TEST_CASE_METHOD(PageControls, "A control's command that fails on a robot") {
  m_rb = OnARobot();
  int ends = 0;
  auto page = MakePage("bad");
  page.Control("Up", m_arm.Bad(ends), a, 2_s);
  Start(page);
  HoldA(true);
  Loops(5);
  CHECK(ends == 1);  // Not started again while the button is down.
  Expect("stopped", "blocked",
         "Up: its command failed: no such motor. " + LET_GO);
  CHECK(Alerts() == std::vector<std::string>{
                        "Arm, \"Up\" stopped: its command failed: no such "
                        "motor"});
}

TEST_CASE_METHOD(PageControls, "Mistakes in controls") {
  auto page = MakePage("bad");
  auto control = [&](std::string_view title, const Motion& motion,
                     const ControllerButton& button,
                     wpi::units::second_t limit = 5_s) {
    page.Control(title, motion, button, limit);
  };
  for (double limit : {0.0, 601.0, std::numeric_limits<double>::quiet_NaN()}) {
    MISTAKE("at most 600 s",
            control("X", m_arm.Go("x"), a, wpi::units::second_t{limit}));
  }
  MISTAKE("needs a title", control(" ", m_arm.Go("x"), a));
  Motion motion = m_arm.Go("x");
  control("X", motion, a);
  MISTAKE("A on controller 0 is already for \"X\"",
          control("Y", m_arm.Go("y"), a));
  MISTAKE("Make a new one for the page", control("Y", motion, b));
  MISTAKE("come from one command framework",
          control("Y", Motion{std::make_shared<OtherSource>()}, b));
  page.Idle(m_arm.Go("idle"));
  MISTAKE("it has one already", page.Idle(m_arm.Go("idle")));

  m_rb->Add(page);
  MISTAKE("before adding it", control("Y", m_arm.Go("y"), b));
  MISTAKE("before adding it", page.Idle(m_arm.Go("y")));
  CHECK(ToJson(page).at("controls").get_array().size() == 1);
}
