#include <functional>
#include <limits>
#include <optional>
#include <stdexcept>
#include <string>
#include <vector>

#include <catch2/generators/catch_generators.hpp>
#include <wpi/nt/BooleanTopic.hpp>
#include <wpi/nt/DoubleTopic.hpp>

#include "Tables.hpp"

// Describing checklists, and the robot's part of a run, over NetworkTables,
// with a made-up dashboard, sensors and time. Tests written by Claude.

using namespace raptaboard;

static Checklist List(const ChecklistOptions& options = {}) {
  return {"list", "List", options};
}

/// What's wrong with a list, which can take until it's added.
static void Wrong(const std::string& says,
                  const std::function<void(Checklist&)>& fill,
                  const ChecklistOptions& options = {}) {
  auto list = List(options);
  auto check = [&] {
    fill(list);
    detail::CheckWhole(list);
    detail::ToJson(list);
  };
  MISTAKE(says, check());
}

static Check Always() {
  return Seen([] { return true; }, {.message = "Wait"});
}

TEST_CASE("Mistakes in checklists") {
  MISTAKE("small letters", Checklist("After match", "A"));
  MISTAKE("needs a title", Checklist("a", " "));
  MISTAKE("at most 40", List({.version = std::string(41, 'x')}));
  MISTAKE("needs a title", List().Confirm("it", ""));
  MISTAKE("small letters", List().Confirm("It", "It"));
  MISTAKE("needs a check", List().Watch("it", "It", Check{nullptr}));

  auto confirm = [](const ConfirmOptions& options) {
    return [=](Checklist& list) { list.Confirm("it", "Do it", options); };
  };
  auto watch = [](const WatchOptions& options) {
    return
        [=](Checklist& list) { list.Watch("it", "Do it", Always(), options); };
  };
  auto enter = [](const EnterOptions& options) {
    return [=](Checklist& list) { list.Enter("it", "Do it", options); };
  };
  Wrong("1 to 80", confirm({}), {.skipReasons = {" "}});
  Wrong("1 to 80", confirm({.skipReasons = {std::string(81, 'x')}}));
  Wrong("start with \"/\"", confirm({.live = {"Telemetry/x"}}));
  Wrong("needs a question", watch({.verdict = Verdict::BOTH}));
  Wrong("has no question", watch({.ask = "Ok?", .verdict = Verdict::ROBOT}));
  Wrong("more than 0", watch({.limit = 0_s}));
  Wrong("more than 0", watch({.limit = wpi::units::second_t{
                                  std::numeric_limits<double>::quiet_NaN()}}));
  Wrong("at most 600", watch({.limit = 601_s}));
  Wrong("above high", enter({.low = 5, .high = 1}));
  Wrong("twice", enter({.choices = {"a", "a"}}));
  Wrong("only for a number", enter({.unit = "V", .choices = {"a"}}));
  Wrong("not both", enter({.choices = {"a"}, .words = true}));
  Wrong("on top of", confirm({.widgets = {{Light("/a", {.at = {0, 0}}),
                                           Light("/b", {.at = {0, 0}})}}}));
  Wrong("outside", confirm({.widgets = {{Light("/a", {.size = {25, 1}})}}}));
  CHECK_THROWS_AS(Checklist("a", " "), ChecklistError);
}

TEST_CASE("Mistakes between steps and lists") {
  Checklist a{"list", "List"};
  a.Confirm("it", "Do it");
  Checklist b{"b", "B"};
  MISTAKE("already has a step", a.Confirm("it", "Again"));
  MISTAKE("no steps", detail::CheckWhole(b));
  b.Sublist(a);
  MISTAKE("already has the list", b.Sublist(a));
  MISTAKE("contain itself", a.Sublist(b));
  Checklist another{"list", "Another"};
  another.Confirm("it", "Do it");
  MISTAKE("already has a step", b.Sublist(another));
  Checklist outer{"outer", "Outer"};
  outer.Sublist(b);
  outer.Sublist(another);
  MISTAKE("Two different checklists", detail::CheckWhole(outer));
}

TEST_CASE("Mistakes in their pages") {
  Page page{"arm", "Arm"};
  auto list = List({.page = page});
  list.Confirm("it", "Do it");
  MISTAKE("has no widgets", detail::CheckWhole(list));
  page.Row(Label("a"));
  detail::CheckWhole(list);
  Page other{"arm", "Another arm"};
  other.Row(Label("b"));
  list.Confirm("spin", "Spin it", {.page = other});
  MISTAKE("two different pages", detail::CheckWhole(list));
}

TEST_CASE("A step's graph shows enough to review") {
  auto graph = [](const Settings& settings) {
    return std::vector{Graph("/a", {.settings = settings})};
  };
  auto list = List();
  list.Confirm("usual", "Look", {.widgets = graph({})});
  list.Confirm(
      "own", "Look",
      {.widgets = graph({{"time_displayed", 5.0}, {"history_kept", 20.0}})});
  list.Watch("long", "W", Always(), {.limit = 60_s, .widgets = graph({})});
  list.Watch("longest", "W", Always(), {.limit = 600_s, .widgets = graph({})});
  list.Watch("short", "W", Always(),
             {.limit = 60_s, .widgets = graph({{"time_displayed", 5}})});
  list.Watch("longer", "W", Always(),
             {.limit = 1_min, .widgets = graph({{"time_displayed", 90}})});
  std::vector<std::pair<double, double>> shown;
  auto steps = detail::ToJson(list).at("steps");
  for (const auto& step : steps.get_array()) {
    const auto& settings = step.at("widgets").at(0).at("properties");
    shown.emplace_back(settings.at("time_displayed").get_number(),
                       settings.at("history_kept").get_number());
  }
  CHECK(shown ==
        std::vector<std::pair<double, double>>{
            {30, 300}, {5, 20}, {75, 300}, {615, 300}, {60, 300}, {90, 300}});
}

TEST_CASE("Which steps wait for the operator") {
  auto zero = [] { return 0.0; };
  auto list = List();
  list.Watch("a", "A", Moved(zero, 1));
  list.Watch("b", "B", Within(zero, 1, 1), {.ask = "Did it?"});
  list.Watch("c", "C", Moved(zero, 1), {.acknowledge = false});
  list.Watch("d", "D", Always());
  list.Watch("e", "E", Always(), {.acknowledge = true});
  std::string waits;
  auto steps = detail::ToJson(list).at("steps");
  for (const auto& step : steps.get_array()) {
    waits += detail::IsTrue(step, "acknowledge") ? 'y' : 'n';
  }
  CHECK(waits == "yynny");
}

namespace {

/// A made-up dashboard that runs a checklist.
class Runs : public Tables {
 public:
  /// Changes the run, and gives what the robot then says about its step.
  json Send(const json& changes) {
    if (!m_sends) {
      m_sends = m_nt.GetStringTopic("/raptaboard/Checklists/Run")
                    .PublishEx("json", json::object(), {.sendAll = true});
    }
    for (const auto& [key, value] : changes.get_object()) {
      m_run[key] = value;
    }
    m_sends.Set(m_run.to_string());
    m_rb->Update();
    return Step();
  }

  json Step() { return Read("/raptaboard/Checklists/Step"); }

  /// Comes to a step the robot has a part in.
  json Open(std::string_view list, std::string_view step) {
    return Send(json::object("id", "run-1", "path", json::array(list), "step",
                             step, "turn", ++m_turn, "open", true, "answered",
                             false));
  }

  void Pass(wpi::units::second_t time) {
    for (auto end = m_now + time; m_now < end - 1_ms;) {
      m_now += 20_ms;
      m_rb->Update();
    }
  }

  Checklist Start() {
    m_rb = MakeRaptaboard("main @ 4a40603");
    Checklist hood{"hood", "Hood"};
    hood.Confirm("bolts", "Bolts");
    Checklist after{"after", "After match"};
    after.Confirm("look", "Look");
    after.Sublist(hood);
    after.Watch("beam", "Beam", BeamBreak([this] { return m_beam; }),
                {.ask = "Broken?"});
    m_rb->Add(after);
    m_rb->Update();
    return after;
  }

  json m_run = json::object();
  int m_turn = 1;
  wpi::nt::StringPublisher m_sends;
  std::optional<Raptaboard> m_rb;
  bool m_beam = false;
  double m_number = 0;
};

}  // namespace

TEST_CASE_METHOD(Runs, "A step of a checklist") {
  Start();
  CHECK(Read("/raptaboard/Checklists/Lists/after").at("code").get_string() ==
        "main @ 4a40603");
  CHECK(Read("/raptaboard/Checklists/Lists/hood").at("title").get_string() ==
        "Hood");
  CheckSame("{}", Step());
  // A step for the operator alone: the robot has nothing to say.
  CheckSame("{}", Send(json::object("id", "run-1", "path", json::array("after"),
                                    "step", "look", "turn", 1, "open", false)));
  CheckSame(R"({"run": "run-1", "turn": 2, "phase": "waiting",
                "message": "Block the beam"})",
            Open("after", "beam"));
  m_beam = true;
  Pass(0.1_s);
  CHECK(Step().at("phase").get_string() == "asking");
  Send(json::object("answered", true));
  m_beam = false;
  Pass(0.6_s);
  CHECK(Step().at("phase").get_string() == "done");
  CHECK(Step().at("passed").get_bool());
  // Tried again: a new turn, and an answer to the old one is gone.
  CheckSame(R"({"run": "run-1", "turn": 3, "phase": "waiting",
                "message": "Block the beam"})",
            Open("after", "beam"));
  CheckSame("{}", Send(json::object("open", false)));
}

TEST_CASE_METHOD(Runs, "The robot comes on in the middle of a run") {
  m_rb = MakeRaptaboard();
  Send(json::object("results", json::array("look")));
  Open("after", "beam");
  Start();
  CHECK(m_rb->Run().at("results").at(0).get_string() == "look");
  CHECK(Step().at("message").get_string() == "Block the beam");
}

TEST_CASE_METHOD(Runs, "raptaboard closing ends the step") {
  Start();
  Open("after", "beam");
  m_sends = {};
  m_rb->Update();
  CheckSame("{}", m_rb->Run());
  CheckSame("{}", Step());
}

TEST_CASE_METHOD(Runs, "A step the code doesn't have") {
  Start();
  Open("after", "beam");
  auto where = GENERATE(R"({"step": "gone"})", R"({"path": ["gone"]})",
                        R"({"path": []})", R"({"path": 3})", R"({"path": [3]})",
                        R"({"step": "look"})", R"({"step": 3})");
  INFO(where);
  auto run = Parse(where);
  run["turn"] = 9;
  auto says = Send(run);
  CHECK(says.at("phase").get_string() == "blocked");
  CHECK(says.at("turn").get_int() == 9);
  CHECK(says.at("message").get_string().contains("doesn't have this step"));
}

TEST_CASE_METHOD(Runs, "Nonsense opens nothing") {
  Start();
  Open("after", "beam");
  auto text = GENERATE("", "hello", "[]", "{}", "3", R"({"open": true})",
                       R"({"open": "yes", "step": "beam"})");
  INFO(text);
  m_sends.Set(text);
  m_rb->Update();
  auto phase = detail::TextIn(Step(), "phase");
  CHECK((!phase || phase == "blocked"));
}

TEST_CASE_METHOD(Runs, "Offering a list") {
  auto after = Start();
  MISTAKE("Add the checklist", m_rb->Offer(Checklist{"after", "Another"}));
  auto offered =
      m_nt.GetStringTopic("/raptaboard/Checklists/Offer").Subscribe("?");
  CHECK(offered.Get() == "");
  m_rb->Offer(after);
  CHECK(offered.Get() == "after");
  Open("after", "beam");
  CHECK(offered.Get() == "");
  m_rb->Offer(after);
  CHECK(offered.Get() == "");  // not while a run is going on
  Send(json::object("open", false, "result", "pass"));
  m_rb->Offer(after);
  CHECK(offered.Get() == "after");
}

TEST_CASE_METHOD(Runs, "What a check reads is shown on its step") {
  m_rb = MakeRaptaboard();
  Checklist arm{"arm", "Arm"};
  arm.Watch("beam", "Beam", BeamBreak([this] { return m_beam; }));
  arm.Watch("turn", "Turn",
            Moved([this] { return m_number; }, 0.5, {.unit = "turns"}));
  m_rb->Add(arm);
  m_beam = true;
  m_number = 1.5;
  std::string readings = "/raptaboard/Checklists/Readings/arm/";
  auto light = m_nt.GetBooleanTopic(readings + "beam").Subscribe(false);
  Open("arm", "beam");
  // What it reads at first is clear, whichever way round it is.
  CHECK_FALSE(light.Get());
  m_beam = false;
  m_rb->Update();
  CHECK(light.Get());
  // Once it has passed, the light still follows the sensor.
  for (bool isBroken : {false, true}) {
    m_beam = !isBroken;
    m_rb->Update();
    CHECK(Step().at("passed").get_bool());
    CHECK(light.Get() == isBroken);
  }
  CHECK_FALSE(Exists(readings + "turn"));  // only the step it's at
  Open("arm", "turn");
  auto number = m_nt.GetDoubleTopic(readings + "turn").Subscribe(-1);
  CHECK(number.Get() == 0);  // from where the step began
  m_number = 0.25;
  m_rb->Update();
  CHECK(number.Get() == 1.25);
  CHECK(Step().at("measured").get_string() == "moved 1.25 turns");
  // Still turning: it says where it is now, for as long as the step is open.
  m_number = 0;
  m_rb->Update();
  CHECK(number.Get() == 1.5);
  CHECK(Step().at("reads").get_string() == "1.5 turns");
}

TEST_CASE_METHOD(Runs, "A step's page is published with the list") {
  m_rb = MakeRaptaboard();
  Page page{"arm", "Arm"};
  page.Row(Label("a"));
  Checklist list{"arm", "Arm"};
  list.Confirm("turn", "Turn it", {.page = page});
  m_rb->Add(list);
  CHECK(Read("/raptaboard/Pages/arm").at("title").get_string() == "Arm");
  Checklist other{"arm", "Arm"};
  other.Confirm("turn", "Turn it");
  MISTAKE("already another", m_rb->Add(other));
}

TEST_CASE_METHOD(Runs, "A team's own check") {
  m_rb = MakeRaptaboard();
  Check warm{[this] {
    return [this](const Look& look) {
      auto now = detail::NumberText(m_number) + " °C";
      if (m_number >= 30) {
        return Progress::Pass(now);
      }
      if (look.last) {
        return Progress::Fail(now, "It never warmed up");
      }
      return Progress::Waiting("Wait");
    };
  }};
  Checklist list{"warm", "Warm"};
  list.Watch("up", "Warm up", warm, {.limit = 1000_ms});
  m_rb->Add(list);
  CHECK(Open("warm", "up").at("message").get_string() == "Wait");
  m_number = 31;
  Pass(0.1_s);
  CHECK(Step().at("measured").get_string() == "31 °C");
  m_number = 12;
  Open("warm", "up");
  Pass(1.1_s);
  CHECK_FALSE(Step().at("passed").get_bool());
  CHECK(Step().at("reason").get_string() == "It never warmed up");
}

static Checklist Failing() {
  Checklist list{"arm", "Arm"};
  list.Watch("odd", "Odd",
             Seen([]() -> bool { throw std::runtime_error("CAN timeout"); }));
  return list;
}

TEST_CASE_METHOD(Runs, "A check that fails stops tests") {
  m_rb = MakeRaptaboard();
  m_rb->Add(Failing());
  MISTAKE("The check of the step \"Odd\" (odd) fails: CAN timeout",
          Open("arm", "odd"));
}

TEST_CASE_METHOD(Runs, "A check that fails fails the step, not the robot") {
  wpi::sim::AlertSim::ResetData();
  m_rb = OnARobot();
  m_rb->Add(Failing());
  auto says = Open("arm", "odd");
  CHECK_FALSE(says.at("passed").get_bool());
  CHECK(says.at("reason").get_string() == "The check failed: CAN timeout");
  CHECK(Alerts() == std::vector<std::string>{
                        "Step \"Odd\" failed: The check failed: CAN timeout"});
  m_rb.reset();
  wpi::sim::AlertSim::ResetData();
}

TEST_CASE("When a list is for") {
  auto [when, text] =
      GENERATE(table<When, std::string>({{When::MATCH, "match"},
                                         {When::DAY, "day"},
                                         {When::REPAIR, "repair"},
                                         {When::ANY, "any"}}));
  auto list = List({.when = when});
  list.Confirm("it", "Do it");
  CHECK(detail::ToJson(list).at("when").get_string() == text);
}

TEST_CASE("A list in a list brings its text, unless the step has its own") {
  Checklist inner{"inner", "Inner", {.text = "From the list"}};
  inner.Confirm("it", "Do it");
  auto text = [&](const auto&... options) {
    auto list = List();
    list.Sublist(inner, options...);
    return detail::ToJson(list).at("steps").at(0).at("text").get_string();
  };
  CHECK(text() == "From the list");
  CHECK(text(SublistOptions{.text = "From the step"}) == "From the step");
}

TEST_CASE_METHOD(Runs, "Let go before the answer, it asks for it again") {
  m_rb = MakeRaptaboard();
  Checklist list{"arm", "Arm"};
  list.Watch("switch", "Switch", Pressed([this] { return m_beam; }),
             {.ask = "Lit?"});
  m_rb->Add(list);
  auto says = [&](std::string_view phase, std::string_view message) {
    CHECK(Step().at("phase").get_string() == phase);
    CHECK(Step().at("message").get_string() == message);
  };
  Open("arm", "switch");
  m_beam = true;
  Pass(0.1_s);
  says("asking", "Keep the switch pressed");
  m_beam = false;
  Pass(0.1_s);
  says("waiting", "Press the switch");
  m_beam = true;
  Pass(0.1_s);
  says("asking", "Keep the switch pressed");
}

TEST_CASE_METHOD(Runs, "A wiring test needs a question") {
  auto isOn = [] { return true; };
  auto guard = NoDropouts(isOn);
  for (const auto& check :
       std::vector<Check>{CanWiring({wpi::CANPort::CAN_S0}), SensorWiring(isOn),
                          WatchUntilDone({guard}),
                          CheckWhile(WatchUntilDone({guard}), {guard})}) {
    m_rb = MakeRaptaboard();
    Checklist without{"wires", "Wires"};
    without.Watch("step", "Step", check);
    CHECK_THROWS_WITH(m_rb->Add(without),
                      Catch::Matchers::ContainsSubstring("needs an ask"));
    Checklist with{"wires", "Wires"};
    with.Watch("step", "Step", check, {.ask = "Done?"});
    m_rb->Add(with);
  }
}

TEST_CASE("Parts that can't work are refused") {
  auto isOn = [] { return true; };
  auto zero = [] { return 0.0; };
  using Wrong = std::invalid_argument;
  CHECK_THROWS_AS(NoCanErrors({}), Wrong);
  CHECK_THROWS_AS(CanWiring({}), Wrong);
  CHECK_THROWS_AS(WatchUntilDone({}), Wrong);
  CHECK_THROWS_AS(CheckWhile(Pressed(isOn), {}), Wrong);
  CHECK_THROWS_AS(NoFlicker(isOn, 1, 1_s), Wrong);
  CHECK_THROWS_AS(NoFlicker(isOn, 6, 0_s), Wrong);
  CHECK_THROWS_AS(ThroughRange(zero, 5, 5), Wrong);
  CHECK_THROWS_AS(ThroughRange(zero, 85, 5), Wrong);
}

TEST_CASE("Each try of a guard starts fresh") {
  bool isOn = false;
  auto guard = NoDropouts([&] { return isOn; }, "The feeder");
  auto first = guard();
  CHECK(first(0_s) == "The feeder dropped out 1×, longest 0 s");
  isOn = true;
  CHECK(first(0.5_s) == "The feeder dropped out 1×, longest 0.5 s");
  CHECK(guard()(1_s) == "");
}

TEST_CASE("The light while it waits to be cleared") {
  using detail::Access;
  bool isBlocked = true;
  auto check = StartFromCleared(
      BeamBreak([&] { return isBlocked; }), [&] { return !isBlocked; },
      "Empty it");
  auto isLit = [&] { return Access::ReadLight(*Access::GetReading(check)); };
  auto first = Access::Begin(check)();
  CHECK(Access::Message(first({.now = 0_s})) == "Empty it");
  CHECK(isLit());
  isBlocked = false;
  CHECK(Access::Message(first({.now = 1_s})) == "Block the beam");
  CHECK_FALSE(isLit());
  isBlocked = true;
  CHECK(isLit());
  // Another try, with the hand still there.
  CHECK(Access::Message(Access::Begin(check)()({.now = 2_s})) == "Empty it");
  CHECK(isLit());
}

TEST_CASE("Waiting to be cleared keeps the rest of the check") {
  using detail::Access;
  auto yes = [] { return true; };
  CHECK_FALSE(Access::GetReading(StartFromCleared(Seen(yes), yes)));
  auto turned = StartFromCleared(Moved([] { return 0.0; }, 1), yes);
  CHECK(Access::IsNumber(*Access::GetReading(turned)));
  CHECK(Access::NeedsAsk(StartFromCleared(SensorWiring(yes), yes)));
}

TEST_CASE("No change has no dropout from the start") {
  CHECK(NoChange([] { return false; })()(0_s) == "");
  CHECK(NoDropouts([] { return false; })()(0_s) ==
        "The signal dropped out 1×, longest 0 s");
}

TEST_CASE("A sensor's own words, and a light that knows which way round") {
  bool isAway = true;
  auto top =
      Triggered([&] { return isAway; }, {.title = "Top", .on = "at the top"});
  const auto* light = detail::Access::GetReading(top);
  REQUIRE(light);
  CHECK_FALSE(detail::Access::ReadLight(*light));
  auto look = detail::Access::Begin(top)();
  CHECK(detail::Access::Reason(look({.last = true})) ==
        "It never read at the top");
  isAway = false;
  CHECK(detail::Access::ReadLight(*light));
  CHECK(detail::Access::Measured(look({})) == "at the top");
}

TEST_CASE("A count that isn't a number") {
  double count = 2;
  auto look = NoIncrease("Errors", [&] { return count; })();
  count = std::numeric_limits<double>::quiet_NaN();
  CHECK(look(0_s) == "");
  count = 2;
  CHECK(look(0_s) == "");
  count = 5;
  CHECK(look(0_s) == "Errors: up 3");
}

TEST_CASE("The CAN buses' names and counts") {
  for (auto bus : {wpi::CANPort::CAN_S4, wpi::CANPort::CAN_D0}) {
    auto counts = detail::ReadCanCounts(bus);
    CHECK(counts.receive + counts.transmit + counts.off == 0);
  }
  int errors = 0;
  detail::CanCountsSource() = [&](wpi::CANPort) {
    return detail::CanCounts{.receive = errors};
  };
  auto look = NoCanErrors({wpi::CANPort::CAN_S4, wpi::CANPort::CAN_D0})();
  errors = 2;
  auto said = look(0_s);
  detail::CanCountsSource() = detail::ReadCanCounts;
  CHECK(said == "CAN_S4: error count up 2; CAN_D0: error count up 2");
}

TEST_CASE_METHOD(Runs, "A check that asks again after the answer") {
  m_rb = MakeRaptaboard();
  Check nagging{[] {
    return [](const Look& look) {
      return look.last ? Progress::Fail("", "Never") : Progress::Ask("Look");
    };
  }};
  Checklist list{"arm", "Arm"};
  list.Watch("nag", "Nag", nagging, {.ask = "Well?", .limit = 1_s});
  m_rb->Add(list);
  CHECK(Open("arm", "nag").at("phase").get_string() == "asking");
  Pass(3_s);  // Waiting for an answer doesn't use up the time.
  CHECK(Step().at("phase").get_string() == "asking");
  CHECK(Send(json::object("answered", true)).at("phase").get_string() ==
        "waiting");
  Pass(1.1_s);
  CHECK(Step().at("reason").get_string() == "Never");
}
