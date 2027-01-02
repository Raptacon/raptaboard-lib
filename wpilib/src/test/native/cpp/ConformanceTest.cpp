#include <cmath>
#include <format>
#include <functional>
#include <limits>
#include <memory>
#include <set>
#include <string>
#include <utility>
#include <vector>

#include <wpi/commands2/button/Trigger.hpp>
#include <wpi/math/util/MathShared.hpp>
#include <wpi/nt/MultiSubscriber.hpp>

#include "MotorTables.hpp"

// The tests that every language shares, in conformance/. Its README explains
// them. A case with both a step and a page runs twice.
// Tests written by Claude.

using namespace raptaboard;

static Check CheckAlone(const json& about, const double& sensor) {
  const auto& [name, given] = *about.at("check").get_object().begin();
  auto number = [&sensor] { return sensor; };
  std::function<bool()> isOn = [&sensor] { return sensor != 0; };
  if (auto filters = about.lookup("filter")) {
    const auto& [filter, seconds] = *filters->get_object().begin();
    wpi::units::second_t time{seconds.at(0).get_number()};
    REQUIRE(filter == "debounced");
    isOn = Debounced(isOn, time);
  }
  StickyOptions options{.sticky = detail::IsTrue(about, "sticky")};
  if (name == "within") {
    return Within(number, given.at(0).get_number(), given.at(1).get_number(),
                  {.unit = "rpm"});
  } else if (name == "moved") {
    return Moved(number, given.at(0).get_number(), {.unit = "turns"});
  } else if (name == "seen") {
    return Seen(isOn);
  } else if (name == "triggered") {
    return Triggered(isOn);
  } else if (name == "triggered_for") {
    return TriggeredFor(isOn, wpi::units::second_t{given.at(0).get_number()});
  } else if (name == "triggered_and_released") {
    return TriggeredAndReleased(isOn, {.sticky = options.sticky});
  } else if (name == "beam_break") {
    return BeamBreak(isOn, options);
  }
  if (name == "through_range") {
    return ThroughRange(number, given.at(0).get_number(),
                        given.at(1).get_number(), {.unit = "turns"});
  } else if (name == "sensor_wiring") {
    return SensorWiring(isOn);
  } else if (name == "can_wiring") {
    return CanWiring({wpi::CANPort::CAN_S0});
  }
  INFO("this runner doesn't know " << name);
  REQUIRE(name == "pressed");
  return Pressed(isOn, options);
}

static std::vector<Guard> Guards(const json& about, const double& sensor) {
  std::vector<Guard> guards;
  auto all = about.lookup("guards");
  if (!all) {
    return guards;
  }
  for (const auto& [name, given] : all->get_object()) {
    if (name == "no_flicker") {
      guards.push_back(
          NoFlicker([&sensor] { return sensor != 0; },
                    static_cast<int>(given.at(0).get_number()),
                    wpi::units::second_t{given.at(1).get_number()}));
    } else if (name == "no_increase") {
      guards.push_back(NoIncrease("Errors", [&sensor] { return sensor; }));
    } else {
      INFO("this runner doesn't know " << name);
      REQUIRE(name == "no_can_errors");
      guards.push_back(NoCanErrors({wpi::CANPort::CAN_S0}));
    }
  }
  return guards;
}

static Check MakeCheck(const json& about, const double& sensor) {
  auto guards = Guards(about, sensor);
  if (about.at("check").contains("watch_until_done")) {
    return WatchUntilDone(guards);
  }
  auto check = CheckAlone(about, sensor);
  if (auto cleared = about.lookup("cleared")) {
    check = StartFromCleared(check, [&sensor, value = cleared->get_bool()] {
      return (sensor != 0) == value;
    });
  }
  return guards.empty() ? check : CheckWhile(check, guards);
}

static bool Is(const json& about, std::string_view option) {
  return detail::IsTrue(about, option);
}

static wpi::units::second_t Limit(const json& about) {
  auto limit = about.lookup("limit");
  return limit ? wpi::units::second_t{limit->get_number()} : 5_s;
}

namespace {

/// WPILib's filters go by its clock, which a robot has in common with this
/// library.
class SameClock : public wpi::math::MathShared {
 public:
  static inline const wpi::units::second_t* s_now = nullptr;

  void ReportErrorV(std::string_view, std::format_args) override {}
  void ReportWarningV(std::string_view, std::format_args) override {}
  wpi::units::second_t GetTimestamp() override { return s_now ? *s_now : 0_s; }
};

class Player : public MotorTables {
 public:
  Player(const json& about, bool isPage)
      : m_about{about.at(isPage ? "page" : "step")}, m_isPage{isPage} {
    SameClock::s_now = &m_now;
    wpi::math::MathSharedStore::SetMathShared(std::make_unique<SameClock>());
    m_rb = MakeRaptaboard();
    detail::CanCountsSource() = [this](wpi::CANPort) {
      const auto& counts = m_inputs.at("can");
      auto count = [&](size_t i) {
        return static_cast<int>(counts.at(i).get_number());
      };
      return detail::CanCounts{count(0), count(1), count(2)};
    };
    wpi::cmd::Trigger{[this] { return Is(m_inputs, "taken"); }}.WhileTrue(
        m_mechanism.Go("taken").WithInterruptBehavior(
            wpi::cmd::Command::InterruptionBehavior::CANCEL_INCOMING));
    wpi::cmd::Trigger{[this] { return Is(m_inputs, "own_button"); }}.WhileTrue(
        m_mechanism.Go("own_button"));
    for (const auto& [name, value] : m_about.get_object()) {
      INFO("this runner doesn't know " << name);
      REQUIRE(std::set<std::string>{"command", "check", "sticky", "ask",
                                    "limit", "toggle", "idle", "filter",
                                    "guards", "cleared"}
                  .contains(name));
    }
    if (isPage) {
      AddPage();
    } else {
      AddStep();
    }
  }

  ~Player() {
    SameClock::s_now = nullptr;
    detail::CanCountsSource() = detail::ReadCanCounts;
  }

  void Play(const json& timeline) {
    const auto& entries = timeline.get_array();
    for (size_t i = 0; i < entries.size(); ++i) {
      const auto& entry = entries[i];
      double began = entry.at("at").get_number();
      double end = i + 1 < entries.size() ? entries[i + 1].at("at").get_number()
                                          : began + 0.5;
      Apply(entry);
      for (int loop = 1; loop <= std::lround((end - began) / LOOP.value());
           ++loop) {
        Loop();
        if (loop * LOOP.value() < 0.1 - 1e-9 || !entry.contains("expect")) {
          continue;
        }
        INFO(std::format("{:.2f} s, after the entry at {} s",
                         began + loop * LOOP.value(), began));
        auto says = Read(m_isPage ? "/raptaboard/PageControls"
                                  : "/raptaboard/Checklists/Step");
        const auto& output = m_mechanism.m_output;
        says["motor"] = output == "stopped" ? "off" : output;
        for (const auto& [key, value] : entry.at("expect").get_object()) {
          auto found = says.lookup(key);
          CheckSame(key, value, found ? *found : json{});
        }
      }
    }
  }

 private:
  void AddStep() {
    Checklist list{"test", "Test"};
    std::string ask = Is(m_about, "ask") ? "Well?" : "";
    std::optional<Check> check;
    if (m_about.contains("check")) {
      check = MakeCheck(m_about, m_sensor);
    }
    if (Is(m_about, "command")) {
      RunOptions options{
          .check = check, .ask = ask, .toggle = Is(m_about, "toggle")};
      if (Is(m_about, "idle")) {
        options.idle = m_mechanism.Go("idle");
      }
      list.Run("step", "Step", m_mechanism.Go("on"), a, Limit(m_about),
               options);
    } else {
      WatchOptions options{.ask = ask};
      if (m_about.contains("limit")) {
        options.limit = Limit(m_about);
      }
      list.Watch("step", "Step", check.value(), options);
    }
    m_rb->Add(list);
  }

  void AddPage() {
    Page page{"test", "Test"};
    page.Row(Label("Test"));
    if (Is(m_about, "idle")) {
      page.Idle(m_mechanism.Go("idle"));
    }
    page.Control("On", m_mechanism.Go("on"), a, Limit(m_about),
                 {.toggle = Is(m_about, "toggle")});
    m_rb->Add(page);
  }

  void Apply(const json& entry) {
    for (const auto& [name, value] : entry.get_object()) {
      if (name == "at" || name == "expect") {
        continue;
      }
      if (name == "cancel_all") {
        m_scheduler.CancelAll();
        continue;
      }
      INFO("this runner doesn't know " << name);
      REQUIRE(m_inputs.contains(name));
      m_inputs[name] = value;
      if (name == "open" && value.get_bool()) {
        ++m_turn;
      }
    }
    const auto& sensor = m_inputs.at("sensor");
    m_sensor = sensor.is_bool() ? sensor.get_bool() : sensor.get_number();
    const auto& mode = m_inputs.at("mode").get_string();
    REQUIRE((mode == "utility" || mode == "teleop" || mode == "auto"));
    DsSim::SetRobotMode(mode == "utility"  ? Mode::UTILITY
                        : mode == "teleop" ? Mode::TELEOPERATED
                                           : Mode::AUTONOMOUS);
    DsSim::SetEnabled(Is(m_inputs, "enabled"));
    DsSim::SetFmsAttached(Is(m_inputs, "fms"));
    bool isThere = Is(m_inputs, "plugged_in");
    PlugIn(isThere);
    m_pad.SetFaceDownButton(isThere && Is(m_inputs, "button"));
    m_updates = Is(m_inputs, "updates");
    Dashboard();
  }

  /// What raptaboard sends.
  void Dashboard() {
    if (!Is(m_inputs, "dashboard")) {
      m_topic = {};
      return;
    }
    if (!m_topic) {
      m_topic = m_isPage
                    ? m_nt.GetStringTopic("/raptaboard/OpenPage")
                          .Publish({.sendAll = true})
                    : m_nt.GetStringTopic("/raptaboard/Checklists/Run")
                          .PublishEx("json", json::object(), {.sendAll = true});
    }
    if (m_isPage) {
      m_topic.Set(Is(m_inputs, "open") ? "test" : "");
    } else {
      m_topic.Set(json::object("id", "run", "turn", m_turn, "path",
                               json::array("test"), "step", "step", "open",
                               m_inputs.at("open"), "answered",
                               m_inputs.at("answered"))
                      .to_string());
    }
  }

  json m_about;
  bool m_isPage;
  Mechanism& m_mechanism = Make("Mechanism");
  json m_inputs = Parse(R"({"mode": "utility", "enabled": false, "fms": false,
                            "button": false, "plugged_in": true, "sensor": 0,
                            "can": [0, 0, 0],
                            "open": true, "dashboard": true, "answered": false,
                            "own_button": false, "taken": false,
                            "updates": true})");
  double m_sensor = 0;
  wpi::nt::StringPublisher m_topic;
  int m_turn = 1;
};

}  // namespace

static void PlayFile(const std::string& name) {
  auto cases = Parse(SharedFile(name));
  REQUIRE(cases.get_array().size() > 10);
  for (const auto& each : cases.get_array()) {
    for (bool isPage : {false, true}) {
      if (each.contains(isPage ? "page" : "step")) {
        DYNAMIC_SECTION(each.at("name").get_string()
                        << (isPage ? " (page)" : " (step)")) {
          Player{each, isPage}.Play(each.at("timeline"));
        }
      }
    }
  }
}

TEST_CASE("The shared checks") { PlayFile("checks.json"); }

TEST_CASE("The shared motor rules") { PlayFile("motors.json"); }

static constexpr auto SETPOINT = "/Tunables/Flywheel/setpoint";
static constexpr auto SPEED = "/Telemetry/Flywheel/speed";

static Page WidgetsPage() {
  Page page{"widgets", "Every widget"};
  page.Row(
      Graph({SPEED, Line(SETPOINT, "Wanted", {.color = "#FF8800"}), "/a/b"},
            {.title = "Speed",
             .size = {6, 3},
             .settings = {{"time_displayed", 10.0}}}));
  page.Row(Graph(SPEED), Gauge(SPEED, 0, 6000),
           Slider(SETPOINT, 0, 6000, {.settings = {{"step", 50}}}));
  page.Row(
      Label("Hands clear", {.settings = {{"background_color", "#224466"}}}),
      Text("/Telemetry/mode"), Number("/a/count", 0));
  page.Row(Number("/a/angle", 1, "rad", "deg"),
           Number("/a/volts", 2, "V", {.title = "Battery"}));
  page.Row(Light("/a/on"), ToggleSwitch("/a/on"), ToggleButton("/a/on"),
           Heading("/a/yaw"), Text("/a/selected/tune"));
  page.Row(Table("/a/offsets"),
           Table("/a/poses", {.dataType = "struct:Pose2d[]"}),
           Pid("/Tunables/pid"), Command("/Tunables/run"));
  page.Row(Camera("Front Camera"), Field("/Telemetry/pose"),
           Widget("Alerts", "/Telemetry/Alerts"));
  page.Row(Widget("SwerveDrive", "/a/drive"), Widget("Mechanism2d", "/a/arm"),
           Widget("Driver Station", "/a/ds"));
  page.Row(Widget("Battery", "/Telemetry/volts",
                  {.settings = {{"low_below", 11.0}}}),
           Light("/a/far", {.at = {20, 1.5}}));
  return page;
}

static Page KeysPage() {
  Page page{"keys", "Keys and hints"};
  page.Row(Label("Keys"));
  page.Deck(Choices(SETPOINT, {{"Slow", 1000}, {"Fast", 4000}}),
            Step(SETPOINT, 100, 0, 6000), Step(SETPOINT, -0.5),
            SetKey("/a/go", true, "Go"), ToggleKey("/a/on"),
            Gauge(SPEED, 0, 6000, {.optional = true}),
            Gauge(SPEED, 0, 6000, {.size = {2, 2}, .optional = true}));
  page.DeckFor("neo", HoldKey("/a/hold", {.at = {1, 1}}), Label("First"));
  page.Hint("Run the intake", Button::FACE_RIGHT, 1,
            {.how = How::HOLD, .name = "mechanisms"});
  page.Hint("Drive", Axis::LEFT_Y, 0);
  page.Hint("Shoot", Axis::RIGHT_TRIGGER, 0, {.label = "R2"});
  return page;
}

static Motion Nothing(wpi::cmd::Subsystem& roller) {
  return roller.Run([] {});
}

static Page ControlsPage(wpi::cmd::Subsystem& roller) {
  wpi::Gamepad driver{1};
  Page page{"controls", "Controls and a hint"};
  page.Row(Label("Hands clear"));
  page.Hint("Lights", Button::FACE_UP, 0);
  page.Control("In", Nothing(roller), {0, Button::FACE_DOWN}, 2.5_s);
  page.Control("Out", Nothing(roller),
               {driver, Button::DPAD_LEFT, {.name = "driver", .label = "Left"}},
               1_min, {.toggle = true});
  page.Idle(Nothing(roller));
  return page;
}

static Checklist Lists(const Page& page, wpi::cmd::Subsystem& roller) {
  auto no = [] { return false; };
  auto zero = [] { return 0.0; };
  Checklist feeder{"feeder",
                   "Feeder",
                   {.when = When::REPAIR,
                    .text = "On blocks.",
                    .skipReasons = {"Feeder is off"}}};
  feeder.Watch("beam", "Block the beam", BeamBreak(no),
               {.ask = "Does it show broken?", .limit = 30_s});
  feeder.Watch("switch", "Press the switch", Pressed(no),
               {.acknowledge = false, .text = "The lower one."});
  feeder.Watch("turn", "Turn the wheel", Moved(zero, 1, {.unit = "turns"}),
               {.page = page});
  feeder.Watch("volts", "Battery", Within(zero, 12.5, 0.5),
               {.limit = 60.5_s, .widgets = {{Graph("/a/volts")}}});
  feeder.Watch("camera", "Plug it in", Seen(no),
               {.ask = "Is it sharp?",
                .verdict = Verdict::OPERATOR,
                .widgets = std::vector<Widget>{}});

  const ControllerButton spin{0, Button::RIGHT_BUMPER};
  feeder.Run("spin", "Spin it", Nothing(roller), spin, 5_s,
             {.check = Within(zero, 2000, 50, {.unit = "rpm"})});
  feeder.Run("look", "Watch it", Nothing(roller), spin, 20_s,
             {.ask = "Is it straight?", .toggle = true});

  Checklist after{"after-match",
                  "After a match",
                  {.when = When::MATCH, .page = page, .version = "3"}};
  after.Confirm("look", "Nothing loose",
                {.text = "Walk round it.",
                 .live = {"/a/b"},
                 .skipReasons = {"Too dark"}});
  after.Confirm(
      "graph", "Look at it",
      {.widgets = {{Graph("/a/b", {.settings = {{"time_displayed", 5.0}}}),
                    Light("/a/on")}}});
  after.Enter("battery", "Battery's voltage",
              {.unit = "V", .low = 0, .high = 15});
  after.Enter("tires", "Wear", {.choices = {"Good", "Worn"}});
  after.Enter("notes", "Notes", {.words = true});
  after.Sublist(feeder, {.skipReasons = {"Not now"}});
  return after;
}

TEST_CASE_METHOD(MotorTables, "The sample is the same in every language") {
  wpi::nt::MultiSubscriber everything{m_nt, {{"/raptaboard/"}}};
  auto rb = MakeRaptaboard("main @ 4a40603");
  auto& roller = Make("Roller");
  auto page = WidgetsPage();
  rb.Add(page);
  rb.Add(KeysPage());
  rb.Add(ControlsPage(roller));
  rb.Add(Lists(page, roller));
  rb.Menu("Auto mode",
          Chooser("/Tunables/Auto/", {.hint = "What autonomous runs"}));
  rb.Menu("Slow", Checkbox("/Tunables/Slow"));
  rb.Menu("Code", Info("/Telemetry/Code/version", {.row = 1, .warn = true}));

  auto expected = Parse(SharedFile("output.json"));
  auto sent = json::object();
  for (const auto& topic : m_nt.GetTopics()) {
    auto name = topic.GetName();
    for (std::string part : {"Pages/", "Checklists/Lists/", "Menus/"}) {
      if (name.starts_with("/raptaboard/" + part)) {
        sent[name] = Read(name);
      }
    }
  }
  CheckSame("sample", expected, sent);
}
