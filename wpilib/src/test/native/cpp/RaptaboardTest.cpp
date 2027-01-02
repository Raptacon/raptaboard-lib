#include <algorithm>
#include <cmath>
#include <filesystem>
#include <fstream>
#include <limits>
#include <memory>
#include <regex>
#include <stdexcept>
#include <string>
#include <vector>

#include <wpi/backend/NetworkTablesTelemetryBackend.hpp>
#include <wpi/math/geometry/Pose2d.hpp>
#include <wpi/nt/DoubleTopic.hpp>
#include <wpi/nt/IntegerTopic.hpp>
#include <wpi/telemetry/TelemetryRegistry.hpp>
#include <wpi/units/voltage.hpp>

#include "Tables.hpp"

// Values, menus, which code it is, and what goes on when one of the robot's
// functions fails.
// Tests written by Claude.

using namespace raptaboard;

namespace {

class Running : public Tables {
 public:
  Running() {
    wpi::sim::AlertSim::ResetData();
    wpi::telemetry::TelemetryRegistry::Reset();
    wpi::telemetry::TelemetryRegistry::RegisterBackend(
        "", std::make_shared<wpi::backend::NetworkTablesTelemetryBackend>(
                m_nt, "/Telemetry"));
  }
  ~Running() {
    wpi::telemetry::TelemetryRegistry::Reset();
    wpi::sim::AlertSim::ResetData();
  }

  double Shown(std::string_view topic) {
    return m_nt.GetDoubleTopic(topic).Subscribe(-1).Get();
  }

  double m_speed = 0;
  bool m_works = false;
};

}  // namespace

TEST_CASE_METHOD(Running, "A number with a unit") {
  auto rb = MakeRaptaboard();
  auto speed =
      rb.Publish("Shooter/speed", [this] { return m_speed; }, {.unit = "rpm"});
  CHECK(speed.Topic() == "/Telemetry/Shooter/speed");
  auto gauge = detail::Access::Data(Gauge(speed, 0, 10));
  CHECK(gauge.title == "speed");
  CHECK(gauge.settings.at("topic").get_string() == speed.Topic());
  CHECK_FALSE(Exists(speed.Topic()));  // nothing before the first update
  m_speed = 2.5;
  rb.Update();
  CHECK(Shown(speed.Topic()) == 2.5);
  CHECK(m_nt.GetTopic(speed.Topic()).GetProperty("unit").get_string() == "rpm");
}

TEST_CASE_METHOD(Running, "What it can send") {
  auto rb = MakeRaptaboard();
  rb.Publish("whole", [] { return 3; });
  rb.Publish("works", [this] { return m_works; });
  rb.Publish("text", [] { return "auto"; });
  rb.Publish("words", [] { return std::string{"auto"}; });
  rb.Publish("numbers", [] { return std::vector{1.0, 2.5}; });
  rb.Publish("empty", [] { return std::vector<std::string>{}; });
  rb.Publish("unit", [] { return 12000_mV; }, {.unit = "mV"});
  rb.Publish("pose", [] { return wpi::math::Pose2d{}; });
  rb.Publish("poses", [] { return std::vector{wpi::math::Pose2d{}}; });
  rb.Update();
  for (const auto& [name, type] :
       std::vector<std::pair<std::string, std::string>>{
           {"whole", "double"},
           {"works", "boolean"},
           {"text", "string"},
           {"words", "string"},
           {"numbers", "double[]"},
           {"empty", "string[]"},
           {"unit", "double"},
           {"pose", "struct:Pose2d"},
           {"poses", "struct:Pose2d[]"}}) {
    INFO(name);
    CHECK(m_nt.GetTopic("/Telemetry/" + name).GetTypeString() == type);
  }
  // WPILib sends SI units, so a unit of one's own would be wrong.
  CHECK(Shown("/Telemetry/unit") == 12);
  CHECK_FALSE(
      m_nt.GetTopic("/Telemetry/unit").GetProperty("unit").get_string() ==
      "mV");
}

TEST_CASE_METHOD(Running, "Mistakes in values") {
  auto rb = MakeRaptaboard();
  auto speed = [this] { return m_speed; };
  rb.Publish("x", speed);
  MISTAKE("already a value named \"/x\"", rb.Publish("/x", speed));
  MISTAKE("a name such as", rb.Publish("/", speed));
  MISTAKE("goes under /Telemetry", rb.Publish("/Telemetry/y", speed));
  MISTAKE("goes under /Telemetry", rb.Publish("Telemetry", speed));
}

TEST_CASE_METHOD(Running, "A value that fails stops tests") {
  auto rb = MakeRaptaboard();
  rb.Publish("x", []() -> double { throw std::runtime_error("CAN timeout"); });
  MISTAKE("Publish(\"x\", ...) fails: CAN timeout", rb.Update());
}

TEST_CASE_METHOD(Running,
                 "On a robot, a value that comes and goes doesn't stop the "
                 "others") {
  auto rb = OnARobot();
  rb.Publish("flaky", [this] {
    if (!m_works) {
      throw std::runtime_error("CAN timeout");
    }
    return "fine";
  });
  rb.Publish("odd", [this] {
    if (!m_works) {
      throw 3;
    }
    return 1;
  });
  rb.Publish("speed", [this] { return m_speed; });
  for (int i = 0; i < 3; ++i) {
    m_works = false;
    m_speed = i;
    rb.Update();
    auto alerts = Alerts();
    std::ranges::sort(alerts);
    CHECK(alerts == std::vector<std::string>{
                        "Value \"flaky\" fails: CAN timeout",
                        "Value \"odd\" fails: it threw something that isn't a "
                        "std::exception"});
    CHECK(Shown("/Telemetry/speed") == i);
    m_works = true;
    rb.Update();
    CHECK(Alerts().empty());
    CHECK(m_nt.GetStringTopic("/Telemetry/flaky").Subscribe("").Get() ==
          "fine");
  }
}

TEST_CASE_METHOD(Running,
                 "On a robot, an error of the library's own turns off that "
                 "part") {
  // Nobody knows of a mistake like that. If there is one, the robot still
  // drives.
  int calls = 0;
  auto rb = detail::Access::Make(
      "", m_nt,
      [&]() -> wpi::units::second_t {
        ++calls;
        throw std::runtime_error("no clock");
      },
      false);
  rb.Publish("speed", [this] { return m_speed; });
  rb.Update();
  m_speed = 2;
  rb.Update();
  CHECK(calls == 2);  // once for each part that needs the time
  CHECK(Alerts() == std::vector<std::string>{
                        "Checklists stopped until the robot's code restarts: "
                        "no clock",
                        "Page buttons stopped until the robot's code restarts: "
                        "no clock"});
  CHECK(Shown("/Telemetry/speed") == 2);
}

TEST_CASE_METHOD(Tables, "Menus come and go") {
  auto rb = MakeRaptaboard();
  rb.Menu("Auto", Chooser("/Tunables/Auto mode/", {.hint = "What runs"}));
  rb.Menu("Code", Info("/Telemetry/Code/version", {.row = 2, .warn = true}));
  CheckSame(R"({"id": "auto", "title": "Auto", "kind": "choices", "row": 3,
                "topic": "/Tunables/Auto mode", "order": 0,
                "hint": "What runs"})",
            Read("/raptaboard/Menus/auto"));
  rb.RemoveMenu("Auto");
  rb.RemoveMenu("Auto");
  CHECK_FALSE(Exists("/raptaboard/Menus/auto"));
  rb.Menu("Auto", Checkbox("/Tunables/Auto", {.row = 1}));
  // Back in its old place.
  CheckSame(R"({"id": "auto", "title": "Auto", "kind": "checkbox", "row": 1,
                "topic": "/Tunables/Auto", "order": 0})",
            Read("/raptaboard/Menus/auto"));
}

TEST_CASE_METHOD(Tables, "A full row of menus") {
  auto rb = MakeRaptaboard();
  for (int i = 0; i < 6; ++i) {
    rb.Menu("Item " + std::to_string(i), Info("/a"));
  }
  MISTAKE("row 3 is full", rb.Menu("Item 6", Info("/a")));
  rb.Menu("Item 5", Info("/b"));  // There already, so it only changes.
  CHECK(Read("/raptaboard/Menus/item-5").at("topic").get_string() == "/b");
  rb.Menu("Item 5", Info("/b", {.row = 1}));
  rb.Menu("Item 6", Info("/a"));
}

TEST_CASE_METHOD(Tables, "Mistakes in menus") {
  auto rb = MakeRaptaboard();
  MISTAKE("letter or number", rb.Menu("", Info("/a")));
  MISTAKE("at most 24", rb.Menu(std::string(25, 'x'), Info("/a")));
  MISTAKE("no row 4", rb.Menu("Auto", Info("/a", {.row = 4})));
  MISTAKE("at most 200",
          rb.Menu("Auto", Info("/a", {.hint = std::string(201, 'x')})));
  MISTAKE("full path", Info("Telemetry/Code"));
  // Characters count, not bytes.
  rb.Menu("Größe ääääääääääääääääää", Info("/a"));
}

static void Git(const std::filesystem::path& folder, const std::string& what) {
  auto command = "git -C \"" + folder.string() +
                 "\" -c user.name=Test -c user.email=test@example.com "
                 "-c commit.gpgsign=false " +
                 what;
  REQUIRE(std::system(command.c_str()) == 0);
}

TEST_CASE("Which code it is, from git") {
  auto folder =
      std::filesystem::temp_directory_path() /
      ("raptaboard-git-" +
       std::to_string(
           std::chrono::steady_clock::now().time_since_epoch().count()));
  std::filesystem::create_directory(folder);
  auto code = [&] { return detail::CodeFromGit(folder.string()); };
  auto write = [&](std::string_view text) {
    std::ofstream{folder / "Robot.cpp"} << text;
  };
  CHECK(code() == "");
  Git(folder, "init -q -b pit");
  write("a");
  Git(folder, "add .");
  Git(folder, "commit -q -m first");
  auto clean = code();
  CHECK(std::regex_match(clean, std::regex{"pit @ [0-9a-f]{7}"}));
  write("b");
  auto changed = code();
  INFO(changed);
  CHECK(changed.starts_with(clean));
  CHECK(std::regex_match(changed,
                         std::regex{".* \\(uncommitted code [0-9a-f]{6}\\)"}));
  CHECK(code() == changed);  // nothing new
  write("c");
  CHECK(code() != changed);  // other code, also uncommitted
  Git(folder, "checkout -q -f --detach");
  CHECK(clean == "pit @ " + code());  // on no branch
  std::filesystem::remove_all(folder);
}

TEST_CASE("Numbers as text") {
  // As Python's and C's %g write them.
  using namespace detail;
  constexpr auto ENDLESS = std::numeric_limits<double>::infinity();
  CHECK(NumberText(2000) == "2000");
  CHECK(NumberText(0.5) == "0.5");
  CHECK(NumberText(1e6) == "1e+06");
  CHECK(NumberText(0.000015) == "1.5e-05");
  CHECK(NumberText(0) == "0");
  CHECK(NumberText(-std::nan("")) == "nan");
  CHECK(AmountText(1, "turns") == "1.0 turns");
  CHECK(AmountText(1, "") == "1");
  CHECK(AmountText(12346, "rpm") == "1.235e+04 rpm");
  CHECK(AmountText(-std::nan(""), "V") == "nan V");
  CHECK(AmountText(-ENDLESS, "") == "-inf");
  CHECK(SecondsText(0.25_s) == "0.2");
}

TEST_CASE_METHOD(Tables, "Menu titles become ids") {
  auto rb = MakeRaptaboard();
  rb.Menu("(Auto) Mode 2!", Info("/a"));
  CHECK(Read("/raptaboard/Menus/auto-mode-2").at("title").get_string() ==
        "(Auto) Mode 2!");
  MISTAKE("no row 0", rb.Menu("Auto", Info("/a", {.row = 0})));
}

TEST_CASE("The usual Raptaboard finds the code and NetworkTables by itself") {
  Raptaboard rb;
  auto nt = wpi::nt::NetworkTableInstance::GetDefault();
  CHECK(nt.GetIntegerTopic("/raptaboard/Format").Subscribe(0).Get() > 0);
  CHECK(nt.GetStringTopic("/raptaboard/Library").Subscribe("").Get() ==
        "raptaboardlib " RAPTABOARD_VERSION " (C++)");
  Checklist list{"usual", "Usual"};
  list.Confirm("it", "Do it");
  rb.Add(list);
  rb.Update();
  auto sent = nt.GetStringTopic("/raptaboard/Checklists/Lists/usual")
                  .SubscribeEx("json", "{}")
                  .Get();
  CHECK(detail::TextIn(Parse(sent), "code").value_or("") ==
        detail::CodeFromGit("."));
}

TEST_CASE("A robot has the code's version from the build") {
  CHECK(detail::FindCode(true) == "");
  const SavedCode code{"main @ 4a40603"};
  CHECK(detail::FindCode(true) == "main @ 4a40603");
  CHECK(detail::FindCode(false) == detail::CodeFromGit("."));
  const SavedCode none{""};
}
