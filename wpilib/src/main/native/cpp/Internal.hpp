#pragma once

// What the library's files share. It isn't in the published headers.

#include <exception>
#include <functional>
#include <map>
#include <memory>
#include <optional>
#include <set>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include <wpi/driverstation/Gamepad.hpp>
#include <wpi/nt/BooleanTopic.hpp>
#include <wpi/nt/DoubleTopic.hpp>
#include <wpi/nt/NetworkTableInstance.hpp>
#include <wpi/nt/StringTopic.hpp>
#include <wpi/units/time.hpp>
#include <wpi/util/Alert.hpp>
#include <wpi/util/json.hpp>

#include "raptaboard/Raptaboard.hpp"

namespace raptaboard::detail {

using wpi::util::json;

// Texts

/// A number as Python's and C's %g write it.
std::string NumberText(double value);
/// A number with its unit, short enough to read at a glance.
std::string AmountText(double value, std::string_view unit);
/// Seconds, with one decimal.
std::string SecondsText(wpi::units::second_t value);
/// Without the white space round it.
std::string Strip(std::string_view text);
bool IsBlank(std::string_view text);
/// How many characters there are, not bytes.
size_t Length(std::string_view text);
std::string Join(const std::vector<std::string>& parts, std::string_view with);
/// Whether it's fit for a page's, step's or list's id.
bool IsId(std::string_view id);

// JSON

/// An empty object. A json is null until something is put in it.
json Object();
/// An empty list.
json List();
/// Throws std::invalid_argument for a number that JSON can't have.
void CheckJson(const json& value);
/// Whether it's an object that has this, and it's true.
bool IsTrue(const json& object, std::string_view key);
/// The text of an object's part, or nothing.
std::optional<std::string> TextIn(const json& object, std::string_view key);

/// This library's version, which the build puts in (see build.gradle).
extern const char* const VERSION;

// raptaboard's list of widgets

namespace catalog {

/// The file's text, which the build puts in (see build.gradle).
extern const char* const TEXT;

struct DeckModel {
  std::string name;
  int columns;
  int rows;
};

const std::vector<DeckModel>& Decks();
void CheckKind(std::string_view kind);
bool NeedsTopic(std::string_view kind);
void CheckSetting(std::string_view kind, std::string_view name);
void CheckDataType(std::string_view kind, std::string_view type);

}  // namespace catalog

// Checks

/// How often something went wrong on a CAN bus.
struct CanCounts {
  int receive = 0;
  int transmit = 0;
  int off = 0;
};

/// Reads WPILib's counts.
CanCounts ReadCanCounts(wpi::CANPort bus);
/// What the checks use. Tests put their own here.
std::function<CanCounts(wpi::CANPort)>& CanCountsSource();

// Widgets and pages

/// Puts a setting in, whether or not the widget has it.
void Put(Widget& widget, std::string_view name, const json& value);

/// "#FF8800" as raptaboard has it. Anything else stays as it is.
json Color(const json& value);

struct Size {
  double columns;
  double rows;
};

Size PageSize(const WidgetData& widget);
Size KeySize(const WidgetData& widget);

struct Placed {
  Widget widget;
  Place at;
};

/// What a button or stick is called, and what it usually does.
struct ControlPlace {
  std::string_view place;
  std::string_view label;
  std::string_view usual;
};

ControlPlace PlaceOf(Button button);
ControlPlace PlaceOf(Axis axis);
bool IsInUse(const wpi::Gamepad& pad, Axis axis);

/// The button that lets motors run.
struct ButtonData {
  int port;
  Button button;
  std::string place;
  std::string label;
  std::string name;
  wpi::Gamepad pad;

  /// For the operator, such as "A on controller 0".
  std::string Text() const;
  /// The controller alone, such as "the driver controller".
  std::string ControllerText() const;
  /// With its number too.
  std::string ToPlugIn() const;
  bool IsSameAs(const ButtonData& other) const {
    return port == other.port && button == other.button;
  }
  bool IsConnected() const { return pad.IsConnected(); }
  bool IsPressed() const { return pad.GetButton(button); }
  json ToJson() const;
};

/// One of a page's buttons that run motors.
struct ControlData {
  std::string title;
  Motion motion;
  ControllerButton button;
  wpi::units::second_t limit;
  bool isToggle;
};

struct HintData {
  json shown;
  std::function<bool()> isInUse;
};

struct PageData {
  std::string id;
  std::string title;
  std::vector<Placed> placed;
  /// By model, in the order they were made.
  std::vector<std::pair<std::string, std::vector<Placed>>> decks;
  std::vector<HintData> hints;
  std::vector<ControlData> controls;
  /// Has the controls' subsystems while the page is open. Null without any.
  std::unique_ptr<MotorOwner> owner;
  bool hasIdle = false;
  /// Whether it's on the dashboard now.
  bool isAdded = false;
  /// From a file: how large raptaboard shows the tab.
  std::optional<json> scale;

  json ToJson() const;
  json Tab() const;
  /// The widgets as a step has them.
  json Containers() const;
  /// Which hints' buttons are in use now.
  json HintsInUse() const;
};

// Checklists

struct StepData {
  std::string id;
  std::string title;
  /// "confirm", "enter", "watch", "run" or "list"
  std::string kind;
  /// What every step can have.
  ConfirmOptions common;

  // For "enter": its unit, range, choices and words.
  EnterOptions enter;

  // For a step that the robot decides.
  std::optional<Check> check;
  std::string ask;
  std::optional<Verdict> verdict;
  std::optional<bool> acknowledge;
  std::optional<wpi::units::second_t> limit;

  // For "run".
  std::optional<Motion> motion;
  std::optional<ControllerButton> button;
  std::optional<Motion> idle;
  bool isToggle = false;
  /// Has its subsystems while it's up. Null until its list is added.
  std::unique_ptr<MotorOwner> owner;

  // For "list".
  std::optional<Checklist> list;

  /// Whether the robot has a part in it.
  bool IsDecided() const { return check || motion; }
  bool IsRun() const { return motion.has_value(); }
  Verdict WhoDecides() const;
  const Reading* GetReading() const;
};

struct ChecklistData {
  std::string id;
  std::string title;
  ChecklistOptions options;
  std::vector<std::shared_ptr<StepData>> steps;
};

/// This list, and every list in it.
std::vector<Checklist> AllLists(const Checklist& list);
/// The pages that it and its lists use.
std::vector<Page> AllPages(const Checklist& list);
/// Gets its steps' motions ready to run. Does nothing the second time.
void OwnMotions(const Checklist& list);
/// Throws for what can only be seen once it's whole.
void CheckWhole(const Checklist& list);
json ToJson(const Checklist& list);

/// Gets at what the public classes keep to themselves.
struct Access {
  static WidgetData& Data(Widget& widget) { return widget.m_data; }
  static const WidgetData& Data(const Widget& widget) { return widget.m_data; }
  static Widget Make(WidgetData data) { return Widget{std::move(data)}; }
  static const std::vector<Widget>& All(const Keys& keys) {
    return keys.m_keys;
  }
  static const std::string& Topic(const Line& line) { return line.m_topic; }
  static const std::string& Name(const Line& line) { return line.m_name; }
  static const std::string& Color(const Line& line) { return line.m_color; }

  static PageData& Data(const Page& page) { return *page.m_data; }
  static ChecklistData& Data(const Checklist& list) { return *list.m_data; }

  static const ButtonData& Data(const ControllerButton& button) {
    return *button.m_data;
  }

  using Kind = Progress::Kind;
  static Kind GetKind(const Progress& progress) { return progress.m_kind; }
  static const std::string& Message(const Progress& progress) {
    return progress.m_message;
  }
  static bool Passed(const Progress& progress) { return progress.m_passed; }
  static const std::string& Measured(const Progress& progress) {
    return progress.m_measured;
  }
  static const std::string& Reason(const Progress& progress) {
    return progress.m_reason;
  }

  static const std::function<Check::Try()>& Begin(const Check& check) {
    return check.m_begin;
  }
  static const Reading* GetReading(const Check& check) {
    return check.m_reading ? &*check.m_reading : nullptr;
  }

  static bool NeedsAsk(const Check& check) { return check.m_needsAsk; }
  static Check WithNeedsAsk(Check check, bool needsAsk) {
    check.m_needsAsk = needsAsk;
    return check;
  }

  static bool IsNumber(const Reading& reading) {
    return static_cast<bool>(reading.m_number);
  }
  static double ReadNumber(const Reading& reading) {
    return reading.m_number();
  }
  static bool ReadLight(const Reading& reading) { return reading.m_light(); }
  static Reading WithLight(Reading reading, std::function<bool()> read) {
    reading.m_light = std::move(read);
    return reading;
  }
  /// The number with its unit, or nothing for a light.
  static std::string Amount(const Reading& reading);
  /// Shows it on its step.
  static Widget ToWidget(const Reading& reading, const std::string& topic);

  /// With failures handled as on a robot, or as in tests.
  static Raptaboard Make(std::string_view code,
                         wpi::nt::NetworkTableInstance nt,
                         std::function<wpi::units::second_t()> clock,
                         bool strict);
};

// At run time

/// What to do when one of the robot's own functions fails.
class Failures {
 public:
  explicit Failures(bool strict) : m_strict{strict} {}

  /// In tests and the simulator a failure stops the program.
  bool IsStrict() const { return m_strict; }
  /// Shows it on the dashboard, and once in the Driver Station.
  void Tell(const std::string& about, const std::string& text);
  /// It works again.
  void Clear(const std::string& about);
  /// In tests and the simulator, throws what a command failed with.
  void Check(const MotorOwner& owner) const;

 private:
  bool m_strict;
  std::map<std::string, wpi::util::Alert> m_alerts;
  std::set<std::string> m_said;
};

/// The values that go out on every update.
class Values {
 public:
  explicit Values(Failures& failures) : m_failures{failures} {}
  /// Gives back its topic.
  std::string Add(std::string_view name,
                  std::function<void(std::string_view)> send,
                  const PublishOptions& options);
  void Update();

 private:
  struct Sent {
    std::string name;
    std::function<void(std::string_view)> send;
    std::string unit;
    bool isUnitSent = false;
  };
  Failures& m_failures;
  std::vector<Sent> m_all;
};

/// The items at the top of the window.
class MenuBar {
 public:
  explicit MenuBar(wpi::nt::NetworkTableInstance nt) : m_nt{nt} {}
  void Add(std::string_view title, const MenuItem& item);
  void Remove(std::string_view title);

 private:
  struct Shown {
    int row;
    std::string text;
    wpi::nt::StringPublisher topic;
  };
  wpi::nt::NetworkTableInstance m_nt;
  std::map<std::string, Shown> m_shown;
  /// Kept when one is removed, so it comes back in its old place.
  std::map<std::string, int> m_order;
};

/// Sends what ElasticLib sends.
class ElasticSender {
 public:
  explicit ElasticSender(wpi::nt::NetworkTableInstance nt);
  void SelectTab(std::string_view tab) { m_tab.Set(tab); }
  void SendNotification(const Notification& notification);

 private:
  wpi::nt::StringPublisher m_tab;
  wpi::nt::StringPublisher m_notification;
};

// Motors

/// When motors may be tested. No option turns these rules off.
namespace rules {

/// Enabled in Utility mode, away from the field.
bool MayRun();
/// The controllers of these buttons that aren't plugged in, by their numbers.
std::vector<std::string> Unplugged(
    const std::vector<ControllerButton>& buttons);
/// What the operator has to do before motors can run, one action on each line.
std::string ToDoFirst(const std::vector<ControllerButton>& buttons);

}  // namespace rules

/// What a step that runs motors is told each loop.
struct Hands {
  /// The step's button is down.
  bool isPressed = false;
  /// Why its motors can't run now. Empty when they can.
  std::string blocked{};
  /// Something else ended its command since the last loop.
  bool isStopped = false;
  /// Other commands that started while its motors ran.
  std::vector<std::string> also{};
  /// What its command stopped with. Empty if nothing.
  std::string failed{};
};

/// Runs the motors of the checklist's step that's up, and keeps everything else
/// off them.
class StepMotors {
 public:
  /// GiveWay is called every loop that a step is up, before it takes its
  /// subsystems: a page's controls let go.
  StepMotors(const Failures& failures, std::function<void()> giveWay)
      : m_failures{failures}, m_giveWay{std::move(giveWay)} {}
  ~StepMotors();
  StepMotors(const StepMotors&) = delete;
  StepMotors& operator=(const StepMotors&) = delete;

  /// Takes the step's subsystems if they aren't ours yet, and reads its button.
  Hands Look(const std::shared_ptr<StepData>& step);
  /// Does what the step decided, every loop. Null: no step is up.
  void Follow(const std::shared_ptr<StepData>& step, bool isMoving);
  /// Stops, and gives the subsystems back to the robot's own commands.
  void Release();

 private:
  const Failures& m_failures;
  std::function<void()> m_giveWay;
  std::shared_ptr<StepData> m_up;
};

/// Runs what the open page's buttons ask for, and keeps everything else off
/// their subsystems.
class PageMotors {
 public:
  explicit PageMotors(Failures& failures) : m_failures{failures} {}
  ~PageMotors();
  PageMotors(const PageMotors&) = delete;
  PageMotors& operator=(const PageMotors&) = delete;

  /// A checklist's step needs its motors now: stops, and waits until it's done.
  void GiveWay();
  /// Decides what runs, every loop, and gives what the dashboard is told.
  json Look(const std::optional<Page>& open, wpi::units::second_t now);
  void Release();

 private:
  /// How many loops after a checklist's step last needed its motors a page may
  /// have them again.
  static constexpr int LOOPS_TO_WAIT = 3;

  PageData& Up() const;
  std::vector<ControllerButton> Buttons() const;
  std::string About(size_t control) const;
  void Press(wpi::units::second_t now);
  void Stop(const std::string& why);
  json Says() const;
  json Blocked(const std::string& why);
  json State(std::string_view phase,
             const std::vector<std::string>& says) const;
  /// All of the page's controls.
  std::set<size_t> All() const;

  Failures& m_failures;
  /// The page that's open, if it has controls.
  std::optional<Page> m_up;
  /// The controls, by their places, whose buttons have to be let go before they
  /// count.
  std::set<size_t> m_down;
  std::optional<size_t> m_running;
  wpi::units::second_t m_ranFrom{0};
  std::string m_whyStopped;
  int m_wait = 0;
};

/**
 * The robot's part of a checklist: the check or the motors of the one step
 * that's open, from when raptaboard opens it until it's decided. raptaboard
 * keeps the run: which step is next, every result, skips and retries.
 *
 * It knows nothing about NetworkTables or commands. Time comes in as an
 * argument.
 */
class OpenStep {
 public:
  OpenStep(std::shared_ptr<StepData> step, wpi::units::second_t now,
           const Failures& failures);

  /// One loop. Answered: the operator said yes to what the check asked. Hands:
  /// for a step that runs motors, its button and whether they can run.
  void Update(wpi::units::second_t now, bool answered, const Hands& hands);
  /// How it's going, as raptaboard gets it (its
  /// schemas/robot/step.schema.json).
  void AddTo(json& says) const;

  bool IsDone() const { return m_phase == Phase::DONE; }
  /// Whether the step's motors may run now.
  bool IsMoving() const { return m_phase == Phase::RUNNING; }
  const std::shared_ptr<StepData>& Step() const { return m_step; }
  /// What the robot's own check or command failed with, if that decided it.
  const std::string& Error() const { return m_error; }

 private:
  enum class Phase {
    WAITING,
    /// For the operator's answer, to go on with the check.
    ASKING,
    /// Its motors can't run yet.
    BLOCKED,
    /// Its motors run once the button is pressed.
    READY,
    RUNNING,
    DONE
  };

  static std::string_view PhaseText(Phase phase);
  void RunMotors(wpi::units::second_t now, const Hands& hands);
  void Start(wpi::units::second_t now);
  void GoOn(wpi::units::second_t now);
  void LetGo(wpi::units::second_t now);
  std::string WhileRunning() const;
  void NoteWhatItSays();
  /// Starts a try of the check, and looks once.
  void Begin();
  void DoLook(const Look& look);
  void Find(const Progress& found);
  void Break(const std::string& error);
  void Decide(const Progress& found);

  std::shared_ptr<StepData> m_step;
  const Failures& m_failures;
  Check::Try m_try;
  Phase m_phase = Phase::WAITING;
  std::string m_message;
  std::optional<Progress> m_found;
  std::string m_error;
  wpi::units::second_t m_waited{0};
  wpi::units::second_t m_looked;
  bool m_answered = false;

  // For a step that runs motors.

  /// Whether the check still looks.
  bool m_isLooking = false;
  /// A button that's already down doesn't start a motor: it has to be let go
  /// first.
  bool m_isArmed = false;
  bool m_isOn = false;
  bool m_wasPressed = false;
  wpi::units::second_t m_ranFrom{0};
  std::string m_whyStopped;
  std::string m_checkSays;
  /// What the check found, while the motors run on for the operator to look.
  std::optional<Progress> m_seen;
};

/// The checklists, and the run that raptaboard has going.
class ChecklistRunner {
 public:
  ChecklistRunner(wpi::nt::NetworkTableInstance nt, std::string_view code,
                  Failures& failures, std::function<void(const Page&)> addPage,
                  std::function<void()> giveWay);
  void Add(const Checklist& list);
  void Offer(const Checklist& list);
  const json& Run() const { return m_run; }
  void Update(wpi::units::second_t now);
  /// Stops the motors.
  void Release() { m_motors.Release(); }

 private:
  bool IsGoing() const;
  void ReadRun(wpi::units::second_t now);
  /// The id of the list that the open step is in.
  std::string Innermost() const;
  std::shared_ptr<StepData> Find() const;
  void ShowStep();
  void ShowReading(const StepData& step);
  void Publish(const std::string& name, const std::string& text);

  wpi::nt::NetworkTableInstance m_nt;
  std::string m_code;
  Failures& m_failures;
  std::function<void(const Page&)> m_addPage;
  StepMotors m_motors;
  std::map<std::string, Checklist> m_lists;
  std::map<std::string, std::string> m_sent;
  std::map<std::string, wpi::nt::StringPublisher> m_published;
  std::map<std::string, wpi::nt::DoublePublisher> m_numbers;
  std::map<std::string, wpi::nt::BooleanPublisher> m_lights;
  wpi::nt::StringSubscriber m_runTopic;
  wpi::nt::StringPublisher m_offer;
  json m_run = Object();
  std::string m_runText;
  /// The run and turn of the step that's open. A new turn is a new try.
  std::optional<std::pair<json, json>> m_opened;
  std::optional<OpenStep> m_open;
};

// The code's version

/// Which code this is. The simulator asks git. A robot has no git, so there
/// it's what the build saved, if it did.
std::string FindCode(bool isReal);
std::string CodeFromGit(const std::string& folder);

}  // namespace raptaboard::detail
