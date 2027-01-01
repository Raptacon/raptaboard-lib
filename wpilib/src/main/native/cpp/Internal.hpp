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
  /// "confirm", "enter", "watch" or "list"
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

  // For "list".
  std::optional<Checklist> list;

  /// Whether the robot has a part in it.
  bool IsDecided() const { return check.has_value(); }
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

  static bool IsNumber(const Reading& reading) {
    return static_cast<bool>(reading.m_number);
  }
  static double ReadNumber(const Reading& reading) {
    return reading.m_number();
  }
  static bool ReadLight(const Reading& reading) { return reading.m_light(); }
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

/// What one of the robot's own functions threw, in words.
std::string Words(std::exception_ptr error);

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

/**
 * The robot's part of a checklist: the check of the one step that's open, from
 * when raptaboard opens it until it's decided. raptaboard keeps the run: which
 * step is next, every result, skips and retries.
 *
 * It knows nothing about NetworkTables. Time comes in as an argument.
 */
class OpenStep {
 public:
  OpenStep(std::shared_ptr<StepData> step, wpi::units::second_t now,
           const Failures& failures);

  /// One loop. Answered: the operator said yes to what the check asked.
  void Update(wpi::units::second_t now, bool answered);
  /// How it's going, as raptaboard gets it (its
  /// schemas/robot/step.schema.json).
  void AddTo(json& says) const;

  bool IsDone() const { return m_phase == Phase::DONE; }
  const StepData& Step() const { return *m_step; }
  /// What the robot's own check failed with, if that decided it.
  const std::string& Error() const { return m_error; }

 private:
  enum class Phase {
    WAITING,
    /// For the operator's answer, to go on with the check.
    ASKING,
    DONE
  };

  void DoLook(const Look& look);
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
};

/// The checklists, and the run that raptaboard has going.
class ChecklistRunner {
 public:
  ChecklistRunner(wpi::nt::NetworkTableInstance nt, std::string_view code,
                  Failures& failures, std::function<void(const Page&)> addPage);
  void Add(const Checklist& list);
  void Offer(const Checklist& list);
  const json& Run() const { return m_run; }
  void Update(wpi::units::second_t now);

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

/// Which code the simulator runs, from git. Empty on a robot.
std::string FindCode();
std::string CodeFromGit(const std::string& folder);

}  // namespace raptaboard::detail
