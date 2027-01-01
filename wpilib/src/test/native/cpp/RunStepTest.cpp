#include <limits>
#include <stdexcept>
#include <string>
#include <tuple>

#include <catch2/generators/catch_generators.hpp>
#include <wpi/commands2/Commands.hpp>
#include <wpi/commands2/InstantCommand.hpp>
#include <wpi/commands2/button/Trigger.hpp>

#include "MotorTables.hpp"

// Checklist steps that run motors: what the operator is told, and what is kept
// off the motors.
// Tests written by Claude.

using namespace raptaboard;

static constexpr auto STEP = "/raptaboard/Checklists/Step";
static const std::string HOLD = "Hold A on controller 0 to start";
static const std::string KEEP = "Keep holding A on controller 0";
static const std::string LET_GO = "Let go of A on controller 0 first";
static constexpr auto STAY =
    wpi::cmd::Command::InterruptionBehavior::CANCEL_INCOMING;

namespace {

class RunSteps : public MotorTables {
 public:
  RunSteps() { m_rb = MakeRaptaboard(); }

  /// The usual step, with a second to stay at its speed.
  void Spin(wpi::units::second_t limit, RunOptions options = {}) {
    Checklist list{"flywheel", "Flywheel"};
    options.check = Within([this] { return m_rpm; }, 2000, 50,
                           {.forTime = 1_s, .unit = "rpm"});
    list.Run("spin", "Spin to 2000 rpm", m_flywheel.Go("test"), a, limit,
             options);
    list.Confirm("look", "Nothing loose");
    m_rb->Add(list);
  }

  /// Comes to a step, or tries it again.
  void Open(std::string_view list, std::string_view step) {
    ++m_turn;
    Send(list, step, true);
  }

  void Close() { Send("flywheel", "spin", false); }

  void Send(std::string_view list, std::string_view step, bool isOpen) {
    m_run.Set(json::object("id", "run-1", "turn", m_turn, "path",
                           json::array(list), "step", step, "open", isOpen)
                  .to_string());
    Loops(2);
  }

  void Begin(std::string_view list, std::string_view step) {
    SetMode(Mode::UTILITY, false);
    Open(list, step);
    SetMode(Mode::UTILITY);
  }

  void BeginSpin(wpi::units::second_t limit, const RunOptions& options = {}) {
    Spin(limit, options);
    Begin("flywheel", "spin");
  }

  /// A list with one step.
  void BeginOne(const Motion& motion, const RunOptions& options) {
    Checklist list{"one", "One"};
    list.Run("go", "Go", motion, a, 5_s, options);
    m_rb->Add(list);
    Begin("one", "go");
  }

  void At(std::string_view phase, const std::string& message) {
    Says(STEP, phase, message);
  }

  std::string Phase() {
    return detail::TextIn(Read(STEP), "phase").value_or("");
  }

  void Found(bool passed, std::string_view what) {
    auto says = Read(STEP);
    REQUIRE(says.at("phase").get_string() == "done");
    CHECK(says.at("passed").get_bool() == passed);
    CHECK(says.at(passed ? "measured" : "reason").get_string() == what);
  }

  void Motor(std::string_view does) { CHECK(m_flywheel.m_output == does); }

  Mechanism& m_flywheel = Make("Flywheel");
  Mechanism& m_drive = Make("Drive");
  wpi::nt::StringPublisher m_run =
      m_nt.GetStringTopic("/raptaboard/Checklists/Run")
          .PublishEx("json", json::object(), {.sendAll = true});
  int m_turn = 0;
  double m_rpm = 0;
};

}  // namespace

TEST_CASE_METHOD(RunSteps, "What the dashboard gets of a motor step") {
  Spin(5_s, {.ask = "Did it settle?"});
  auto step = Read("/raptaboard/Checklists/Lists/flywheel").at("steps").at(0);
  CHECK(step.at("kind").get_string() == "run");
  CHECK(step.at("control").get_string() == "hold");
  CHECK(step.at("limit_s").get_number() == 5);
  CheckSame(R"({"port": 0, "button": "face_down", "label": "A"})",
            step.at("controller"));
  CHECK(step.at("verdict").get_string() == "both");
  CHECK(step.at("acknowledge").get_bool());
}

TEST_CASE_METHOD(RunSteps, "From holding to the answer") {
  BeginSpin(5_s, {.ask = "Did the graph settle?"});
  At("ready", HOLD);
  Motor("stopped");  // Its default command is off: the step has it.
  HoldA(true);
  At("running", KEEP + ". Waiting for 2000 rpm");
  Motor("test");
  m_rpm = 2010;
  WaitFor(1.2_s);
  // The robot is content, and it runs on for the operator to look.
  At("running", "The robot saw 2010 rpm for 1.0 s. " + KEEP +
                    " and look:\nDid the graph settle?\nLet go to answer");
  WaitFor(2_s);
  Motor("test");
  HoldA(false);
  Found(true, "2010 rpm for 1.0 s");
  Motor("stopped");  // Its default command stays off until the step is closed.
  Close();
  CheckSame("{}", Read(STEP));
  Loop();
  Motor("default");
}

TEST_CASE_METHOD(RunSteps, "Other ways to stop looking ask too") {
  BeginSpin(3_s, {.ask = "Did the graph settle?"});
  m_rpm = 2000;
  HoldA(true);
  WaitFor(1.2_s);
  CHECK(Phase() == "running");
  if (GENERATE(true, false)) {
    WaitFor(2_s);
  } else {
    SetMode(Mode::UTILITY, false);
  }
  Found(true, "2000 rpm for 1.0 s");
  Motor("stopped");
}

TEST_CASE_METHOD(RunSteps, "The robot's no stops it, and nobody is asked") {
  BeginSpin(2_s, {.ask = "Did the graph settle?"});
  HoldA(true);
  WaitFor(2.1_s);
  Found(false, "It has to stay within 50 of 2000");
  Motor("stopped");
}

TEST_CASE_METHOD(
    RunSteps, "Letting go stops it in two loops, and the check starts over") {
  BeginSpin(5_s);
  m_rpm = 2000;
  HoldA(true);
  WaitFor(0.8_s);
  HoldA(false);
  Motor("stopped");
  At("ready", "Stopped before it was done. " + HOLD);
  HoldA(true);
  WaitFor(0.8_s);
  CHECK(Phase() == "running");
  WaitFor(0.4_s);
  Found(true, "2000 rpm for 1.0 s");
  WaitFor(1_s);
  Motor("stopped");  // Still held, and done all the same.
}

TEST_CASE_METHOD(RunSteps, "The next try needs a new press") {
  BeginSpin(2_s);
  HoldA(true);
  WaitFor(2.1_s);
  CHECK_FALSE(Read(STEP).at("passed").get_bool());
  Open("flywheel", "spin");
  At("blocked", LET_GO);
  Motor("stopped");
  HoldA(false);
  HoldA(true);
  Motor("test");
}

TEST_CASE_METHOD(RunSteps, "The operator alone decides") {
  Checklist list{"alone", "Alone"};
  list.Run("turn", "Turn it", m_flywheel.Go("test"), a, 2_s,
           {.ask = "Did it turn the right way?"});
  m_rb->Add(list);
  Begin("alone", "turn");
  HoldA(true);
  WaitFor(1_s);
  At("running",
     KEEP + " and look:\nDid it turn the right way?\nLet go to answer");
  if (GENERATE(true, false)) {
    HoldA(false);
    CHECK(Read(STEP).at("passed").get_bool());
    CHECK(Read(STEP).at("measured").get_string().starts_with("ran for 1.0"));
  } else {
    // There's a time limit all the same.
    WaitFor(1.2_s);
    Found(true, "ran for 2 s");
  }
  Motor("stopped");
}

TEST_CASE_METHOD(RunSteps, "A check with no last word still has a time limit") {
  Check endless{[] {
    return [](const Look&) { return Progress::Waiting("Listening"); };
  }};
  BeginOne(m_flywheel.Go("test"), {.check = endless});
  HoldA(true);
  At("running", KEEP + ". Listening");
  WaitFor(5.2_s);
  Found(false, "Took longer than 5 s");
  Motor("stopped");
}

TEST_CASE_METHOD(RunSteps, "A toggle step") {
  BeginSpin(5_s, {.ask = "Did the graph settle?", .toggle = true});
  At("ready", "Press A on controller 0 to start");
  HoldA(true);
  HoldA(false);
  WaitFor(0.5_s);
  At("running", "Press A on controller 0 to stop. Waiting for 2000 rpm");
  Motor("test");
  m_rpm = 2000;
  WaitFor(1.2_s);
  At("running",
     "The robot saw 2000 rpm for 1.0 s. Leave it running and look:\n"
     "Did the graph settle?\nPress A on controller 0 to stop it and answer");
  HoldA(true);
  Found(true, "2000 rpm for 1.0 s");
  Motor("stopped");
}

TEST_CASE_METHOD(RunSteps, "The next motor step needs a new press") {
  auto& second = Make("Second");
  auto isUp = Seen([this] { return m_rpm > 0; });
  Checklist list{"two", "Two"};
  list.Run("one", "One", m_flywheel.Go("test one"), a, 5_s, {.check = isUp});
  list.Run("two", "Two", second.Go("test two"), a, 5_s, {.check = isUp});
  m_rb->Add(list);
  Begin("two", "one");
  HoldA(true);
  m_rpm = 1;
  WaitFor(1_s);
  CHECK(Read(STEP).at("passed").get_bool());
  Open("two", "two");
  Loop();
  At("blocked", LET_GO);
  Motor("default");
  CHECK(second.m_output == "stopped");
}

TEST_CASE_METHOD(RunSteps, "When a step may not run") {
  auto [mode, isEnabled, hasFms, says] =
      GENERATE(table<Mode, bool, bool, std::string>(
          {{Mode::UTILITY, false, false, CLEAR_AND_ENABLE},
           {Mode::TELEOPERATED, true, false, PICK_UTILITY},
           {Mode::UTILITY, true, true, ON_THE_FIELD}}));
  BeginSpin(5_s);
  HoldA(true);
  Motor("test");
  SetMode(mode, isEnabled, hasFms);
  At("blocked", says);
  CHECK(m_flywheel.m_output != "test");
  SetMode(Mode::UTILITY);
  // Held all along, and it still doesn't start again by itself.
  At("blocked", LET_GO);
  Motor("stopped");
}

TEST_CASE_METHOD(RunSteps,
                 "A step waiting for its answer gives the robot back") {
  BeginSpin(5_s);
  m_rpm = 2000;
  HoldA(true);
  WaitFor(1.2_s);
  Found(true, "2000 rpm for 1.0 s");
  Motor("stopped");
  SetMode(Mode::TELEOPERATED);
  Loop();
  Motor("default");
  Found(true, "2000 rpm for 1.0 s");
}

TEST_CASE_METHOD(RunSteps, "A missing controller is said before enabling") {
  Spin(5_s);
  PlugIn(false);
  SetMode(Mode::UTILITY, false);
  Open("flywheel", "spin");
  At("blocked",
     "1. Plug in controller 0\n"
     "2. Check that everyone is clear of the robot\n"
     "3. Click Enable in the Driver Station");
  SetMode(Mode::TELEOPERATED, false);
  At("blocked",
     "1. Plug in controller 0\n"
     "2. Pick Utility mode in the Driver Station\n"
     "3. Check that everyone is clear of the robot\n"
     "4. Click Enable in the Driver Station");
  SetMode(Mode::UTILITY);
  At("blocked", "Plug in controller 0");
}

TEST_CASE_METHOD(RunSteps,
                 "A normal button for the same subsystem does nothing") {
  wpi::cmd::Trigger{Normal(Button::FACE_RIGHT)}.WhileTrue(
      m_flywheel.Go("normal"));
  BeginSpin(5_s);
  HoldB(true);
  Motor("stopped");
  HoldA(true);
  Motor("test");
  HoldA(false);
  Close();
  HoldB(false);
  HoldB(true);
  Motor("normal");
}

TEST_CASE_METHOD(RunSteps, "It can own more subsystems") {
  BeginOne(Motion(m_flywheel.Go("test"), &m_drive), {.ask = "Well?"});
  CHECK(m_drive.m_output == "stopped");
}

TEST_CASE_METHOD(RunSteps, "An idle command can hold another subsystem") {
  BeginSpin(5_s, {.idle = m_drive.Go("hold position")});
  CHECK(m_drive.m_output == "hold position");
  HoldA(true);
  CHECK(m_drive.m_output == "stopped");
  HoldA(false);
  CHECK(m_drive.m_output == "hold position");
}

TEST_CASE_METHOD(RunSteps, "Cancel all stops it until the button is let go") {
  BeginSpin(5_s);
  HoldA(true);
  m_scheduler.CancelAll();
  Loops(3);
  At("blocked", "Something else stopped it. " + LET_GO);
  Motor("stopped");
  HoldA(false);
  At("ready", "Something else stopped it. " + HOLD);
  HoldA(true);
  Motor("test");
}

TEST_CASE_METHOD(RunSteps, "A command that won't give way") {
  Spin(5_s);
  SetMode(Mode::UTILITY);
  auto climb =
      m_flywheel.Go("climb").WithInterruptBehavior(STAY).WithName("Climb");
  m_scheduler.Schedule(climb);
  Open("flywheel", "spin");
  At("blocked", "Climb is using the Flywheel: stop it first");
  Motor("climb");
  m_scheduler.Cancel(climb);
}

TEST_CASE_METHOD(RunSteps, "Another command that starts is pointed out") {
  wpi::cmd::Trigger{Normal(Button::FACE_DOWN)}.WhileTrue(
      m_drive.Go("Snap to 0"));
  BeginSpin(5_s);
  HoldA(true);
  WaitFor(0.1_s);
  At("running", KEEP + ". Waiting for 2000 rpm\nAlso started: Snap to 0");
  HoldA(false);
  // Still there to read once the hand is free. The drivetrain's default
  // command, which is back, isn't.
  At("ready",
     "Stopped before it was done. " + HOLD + "\nAlso started: Snap to 0");
}

TEST_CASE_METHOD(RunSteps, "A command that ends by itself isn't repeated") {
  int starts = 0;
  // A command that's a class of its own needs no ToPtr().
  BeginOne(wpi::cmd::InstantCommand{[&] { ++starts; }, {&m_flywheel}},
           {.ask = "Well?"});
  HoldA(true);
  WaitFor(1_s);
  CHECK(starts == 1);
}

TEST_CASE_METHOD(RunSteps, "Mistakes in motor steps") {
  auto wrong = [&](std::string_view id, wpi::units::second_t limit,
                   const RunOptions& options) {
    Checklist list{id, "Bad"};
    list.Run("a", "A", m_flywheel.Go("x"), a, limit, options);
    m_rb->Add(list);
  };
  MISTAKE("Bad, step \"a\" needs a check, or an ask", wrong("none", 5_s, {}));
  MISTAKE("needs a check, or an ask",
          wrong("both", 5_s, {.ask = "Well?", .verdict = Verdict::BOTH}));
  MISTAKE("needs a check that has a function",
          wrong("empty", 5_s, {.check = Check{nullptr}}));
  MISTAKE("the limit is more than 0 and at most 600 s, not 0",
          wrong("limit", 0_s, {.ask = "Well?"}));
  MISTAKE("has no subsystem", Motion{wpi::cmd::None()});
  MISTAKE("numbered 0 to 5", ControllerButton(6, Button::FACE_DOWN));
  MISTAKE("can't show the button", ControllerButton(0, Button::GUIDE));

  Motion motion = m_flywheel.Go("x");
  Checklist twice{"twice", "Twice"};
  twice.Run("a", "A", motion, a, 5_s, {.ask = "Well?"});
  twice.Run("b", "B", motion, b, 5_s, {.ask = "Well?"});
  MISTAKE(
      "Twice, step \"b\": its command (or idle) can't be used here. Make a "
      "new one",
      m_rb->Add(twice));
}

TEST_CASE_METHOD(RunSteps, "A list with motors can be added again") {
  Checklist list{"again", "Again"};
  list.Run("go", "Go", m_flywheel.Go("test"), a, 5_s, {.ask = "Well?"});
  m_rb->Add(list);
  list.Confirm("look", "Nothing loose");
  m_rb->Add(list);
  Begin("again", "go");
  HoldA(true);
  Motor("test");
}

TEST_CASE_METHOD(RunSteps, "A command that fails stops tests") {
  int ends = 0;
  BeginOne(m_flywheel.Bad(ends), {.ask = "Did it move?"});
  CHECK_THROWS_WITH(HoldA(true), "no such motor");
  Motor("stopped");
}

TEST_CASE_METHOD(RunSteps, "On a robot the step fails, and the motors stop") {
  m_rb = OnARobot();
  int ends = 0;
  BeginOne(m_flywheel.Bad(ends), {.ask = "Did it move?"});
  HoldA(true);
  WaitFor(0.5_s);
  Motor("stopped");
  CHECK(ends == 1);  // stopped once, and not started again
  Found(false, "The command failed: no such motor");
  CHECK(Alerts() == std::vector<std::string>{
                        "Step \"Go\" failed: The command failed: no such "
                        "motor"});
  HoldA(false);
  Close();
  WaitFor(0.1_s);
  Motor("default");  // Given back.
}

TEST_CASE_METHOD(RunSteps, "On a robot, one that fails while ending") {
  m_rb = OnARobot();
  BeginOne(m_flywheel.Go("bad").FinallyDo(
               [] { throw std::runtime_error("no such motor"); }),
           {.ask = "Did it move?"});
  HoldA(true);
  Motor("bad");
  HoldA(false);
  WaitFor(0.1_s);
  Motor("stopped");
  CHECK(Read(STEP).at("passed").get_bool());
}

TEST_CASE_METHOD(RunSteps,
                 "On a robot, a part that stops gives the motors back") {
  bool isBroken = false;
  m_rb = detail::Access::Make(
      "", m_nt,
      [&] {
        if (isBroken) {
          throw std::runtime_error("no clock");
        }
        return m_now;
      },
      false);
  BeginSpin(5_s);
  HoldA(true);
  Motor("test");
  isBroken = true;
  Loops(3);
  Motor("default");
}

TEST_CASE_METHOD(RunSteps, "With the Raptaboard gone, so are its motors") {
  BeginSpin(5_s);
  HoldA(true);
  Motor("test");
  m_rb = MakeRaptaboard();
  Motor("stopped");
  Loops(2);
  Motor("default");
}

TEST_CASE_METHOD(RunSteps, "The same command twice is pointed out once") {
  BeginSpin(5_s);
  HoldA(true);
  auto snap = m_drive.Go("Snap to 0");
  for (int i = 0; i < 2; ++i) {
    m_scheduler.Schedule(snap);
    Loops(2);
    m_scheduler.Cancel(snap);
    Loops(2);
  }
  At("running", KEEP + ". Waiting for 2000 rpm\nAlso started: Snap to 0");
}

TEST_CASE_METHOD(RunSteps, "A check that measures and says nothing") {
  bool isThere = false;
  BeginOne(m_flywheel.Go("test"),
           {.check = Seen([&] { return isThere; }), .ask = "Well?"});
  HoldA(true);
  At("running", KEEP);
  isThere = true;
  Loops(2);
  At("running", KEEP + " and look:\nWell?\nLet go to answer");
  HoldA(false);
  CHECK(Read(STEP).at("passed").get_bool());
  CHECK_FALSE(Read(STEP).contains("measured"));
}
