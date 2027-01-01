#include <cmath>
#include <format>
#include <limits>
#include <set>
#include <string>
#include <utility>
#include <vector>

#include <wpi/nt/MultiSubscriber.hpp>

#include "Tables.hpp"

// The tests that every language shares, in conformance/. Its README explains
// them. Motors aren't written in C++ yet, so motors.json isn't played, and the
// sample is compared without its motors.
// Tests written by Claude.

using namespace raptaboard;

static constexpr auto LOOP = 20_ms;

static double Input(const json& sensor) {
  return sensor.is_bool() ? (sensor.get_bool() ? 1 : 0) : sensor.get_number();
}

static Check MakeCheck(const json& about, const double& sensor) {
  const auto& [name, given] = *about.at("check").get_object().begin();
  auto number = [&sensor] { return sensor; };
  auto isOn = [&sensor] { return sensor != 0; };
  OnThenOffOptions options{.sticky = detail::IsTrue(about, "sticky")};
  if (name == "within") {
    return Within(number, given.at(0).get_number(), given.at(1).get_number(),
                  {.unit = "rpm"});
  } else if (name == "moved") {
    return Moved(number, given.at(0).get_number(), {.unit = "turns"});
  } else if (name == "seen") {
    return Seen(isOn);
  } else if (name == "beam_break") {
    return BeamBreak(isOn, options);
  }
  INFO("this runner doesn't know " << name);
  REQUIRE(name == "pressed");
  return Pressed(isOn, options);
}

static void Play(const json& about) {
  Tables tables;
  auto rb = tables.MakeRaptaboard();
  double sensor = 0;
  const auto& settings = about.at("step");
  for (const auto& [name, value] : settings.get_object()) {
    INFO("this runner doesn't know " << name);
    REQUIRE(std::set<std::string>{"check", "sticky", "ask", "limit"}.contains(
        name));
  }
  WatchOptions options;
  if (detail::IsTrue(settings, "ask")) {
    options.ask = "Well?";
  }
  if (auto limit = settings.lookup("limit")) {
    options.limit = wpi::units::second_t{limit->get_number()};
  }
  Checklist list{"test", "Test"};
  list.Watch("step", "Step", MakeCheck(settings, sensor), options);
  rb.Add(list);

  auto run = json::object("id", "run", "turn", 1, "path", json::array("test"),
                          "step", "step", "open", true, "answered", false);
  auto topic = tables.m_nt.GetStringTopic("/raptaboard/Checklists/Run")
                   .PublishEx("json", json::object(), {.sendAll = true});
  const auto& timeline = about.at("timeline").get_array();
  for (size_t i = 0; i < timeline.size(); ++i) {
    const auto& entry = timeline[i];
    for (const auto& [name, value] : entry.get_object()) {
      if (name == "sensor") {
        sensor = Input(value);
      } else if (name == "answered" || name == "open") {
        run[name] = value;
        if (name == "open" && value.get_bool()) {
          run["turn"] = run.at("turn").get_int() + 1;
        }
      } else {
        INFO("this runner doesn't know " << name);
        REQUIRE((name == "at" || name == "expect"));
      }
    }
    topic.Set(run.to_string());
    double began = entry.at("at").get_number();
    double end = i + 1 < timeline.size() ? timeline[i + 1].at("at").get_number()
                                         : began + 0.5;
    for (int loop = 1; loop <= std::lround((end - began) / LOOP.value());
         ++loop) {
      tables.m_now += LOOP;
      rb.Update();
      if (loop * LOOP.value() < 0.1 - 1e-9 || !entry.contains("expect")) {
        continue;
      }
      INFO(std::format("{:.2f} s, after the entry at {} s",
                       began + loop * LOOP.value(), began));
      auto says = tables.Read("/raptaboard/Checklists/Step");
      for (const auto& [key, value] : entry.at("expect").get_object()) {
        auto found = says.lookup(key);
        CheckSame(key, value, found ? *found : json{});
      }
    }
  }
}

TEST_CASE("The shared checks") {
  auto cases = Parse(SharedFile("checks.json"));
  REQUIRE(cases.get_array().size() > 10);
  for (const auto& each : cases.get_array()) {
    DYNAMIC_SECTION(each.at("name").get_string()) { Play(each); }
  }
}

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

static Checklist Lists(const Page& page) {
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

TEST_CASE_METHOD(Tables, "The sample is the same in every language") {
  wpi::nt::MultiSubscriber everything{m_nt, {{"/raptaboard/"}}};
  auto rb = MakeRaptaboard("main @ 4a40603");
  auto page = WidgetsPage();
  rb.Add(page);
  rb.Add(KeysPage());
  rb.Add(Lists(page));
  rb.Menu("Auto mode",
          Chooser("/Tunables/Auto/", {.hint = "What autonomous runs"}));
  rb.Menu("Slow", Checkbox("/Tunables/Slow"));
  rb.Menu("Code", Info("/Telemetry/Code/version", {.row = 1, .warn = true}));

  auto expected = Parse(SharedFile("output.json"));
  // What's still to come with motors.
  expected.erase("/raptaboard/Pages/controls");
  auto& steps = expected.at("/raptaboard/Checklists/Lists/feeder")
                    .at("steps")
                    .get_array();
  REQUIRE(std::erase_if(steps, [](const json& step) {
            return step.at("kind").get_string() == "run";
          }) == 2);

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
