#pragma once

#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include <wpi/units/time.hpp>

#include "raptaboard/Checks.hpp"
#include "raptaboard/Controllers.hpp"
#include "raptaboard/Motion.hpp"
#include "raptaboard/Page.hpp"

namespace raptaboard {

/// When a checklist is for.
enum class When { MATCH, DAY, REPAIR, ANY };

/// Who decides whether a step worked. BOTH means both have to agree.
enum class Verdict { ROBOT, OPERATOR, BOTH };

/// What a checklist can have.
struct ChecklistOptions {
  When when = When::ANY;
  /// Shown before the first step.
  std::string text{};
  /// Reasons to skip a step, before the usual ones.
  std::vector<std::string> skipReasons{};
  /// A page to open with it. It's added with the checklist.
  std::optional<Page> page{};
  /// Your own number for it, for the report.
  std::string version{};
};

/// What a step for the operator alone can have.
struct ConfirmOptions {
  /// More about what to do.
  std::string text{};
  /// Topics whose values are shown.
  std::vector<std::string> live{};
  /// Widgets on the step.
  std::optional<std::vector<Widget>> widgets{};
  /// Reasons to skip this step, before the checklist's.
  std::vector<std::string> skipReasons{};
  /// A page to open for this step. It's added with the checklist.
  std::optional<Page> page{};
};

/// What a step where something is filled in can have. Usually it's a number.
struct EnterOptions {
  /// Such as "V".
  std::string unit{};
  std::optional<double> low{};
  std::optional<double> high{};
  /// Pick one of these instead of a number.
  std::vector<std::string> choices{};
  /// Write words instead of a number.
  bool words = false;
  std::string text{};
  std::vector<std::string> live{};
  std::optional<std::vector<Widget>> widgets{};
  std::vector<std::string> skipReasons{};
  std::optional<Page> page{};
};

/// What a step that the robot decides can have.
struct WatchOptions {
  /// A question for the operator, who then has to agree.
  std::string ask{};
  /// The step fails after this long. Usually it waits.
  std::optional<wpi::units::second_t> limit{};
  /// Usually BOTH with a question, and ROBOT without.
  std::optional<Verdict> verdict{};
  /// Whether it waits for Next once it has passed. Usually it does, unless the
  /// check is Seen.
  std::optional<bool> acknowledge{};
  std::string text{};
  std::vector<std::string> live{};
  /// Instead of the widget that shows what the check reads.
  std::optional<std::vector<Widget>> widgets{};
  std::vector<std::string> skipReasons{};
  std::optional<Page> page{};
};

/// What a step that runs motors can have. It needs a check or a question.
struct RunOptions {
  /// How the robot decides, looking only while the motors run. Left out, the
  /// operator decides once they've let go.
  std::optional<Check> check{};
  /// A question for the operator. With one, the motors run on after the check
  /// has passed, for as long as the button is held, so there's time to look.
  std::string ask{};
  /// One press starts the motors and the next stops them, for when a person
  /// can't hold the button and do the step too. Disabling the robot stops them
  /// too.
  bool toggle = false;
  /// Runs while the button isn't held. An arm needs one that holds it up, as
  /// its default command is off.
  std::optional<Motion> idle{};
  /// Usually BOTH with a check and a question, and otherwise who has one.
  std::optional<Verdict> verdict{};
  /// Whether it waits for Next once it has passed.
  std::optional<bool> acknowledge{};
  std::string text{};
  std::vector<std::string> live{};
  /// Instead of the widget that shows what the check reads.
  std::optional<std::vector<Widget>> widgets{};
  std::vector<std::string> skipReasons{};
  std::optional<Page> page{};
};

/// What another checklist, as a step, can have. Its options are
/// ConfirmOptions' own.
using SublistOptions = ConfirmOptions;

namespace detail {
struct ChecklistData;
}  // namespace detail

/**
 * Steps for the pit, one after the other. Make one, add its steps, and give it
 * to Raptaboard::Add. Copies are the same checklist, as with a pointer.
 */
class Checklist {
 public:
  /**
   * @param id small letters, digits and "-", such as "after-match"
   * @param title its name
   * @param options what's different from usual
   */
  Checklist(std::string_view id, std::string_view title,
            const ChecklistOptions& options = {});

  const std::string& Id() const;
  const std::string& Title() const;

  /// A step that the operator looks at, and says whether it's right.
  void Confirm(std::string_view id, std::string_view title,
               const ConfirmOptions& options = {});

  /// A step where the operator fills in a number, a choice or words.
  void Enter(std::string_view id, std::string_view title,
             const EnterOptions& options = {});

  /// A step that the robot decides by itself, by looking at its sensors.
  void Watch(std::string_view id, std::string_view title, const Check& check,
             const WatchOptions& options = {});

  /**
   * A step that runs motors while a person holds a controller button.
   *
   * They run only while the robot is enabled in Utility mode with no FMS, and
   * stop when the button is let go, the check has decided, or the time is up.
   *
   * @param id its short name, used once in its list
   * @param title what to do, in a few words
   * @param motion the command, made for this step only. Ending it must stop the
   * motors
   * @param button the button to hold
   * @param limit the longest it may run at a time; 600 s at most
   * @param options its check or its question, and what's different from usual
   */
  void Run(std::string_view id, std::string_view title, const Motion& motion,
           const ControllerButton& button, wpi::units::second_t limit,
           const RunOptions& options);

  /// Another checklist as a step. Steps added to that one later count too.
  void Sublist(const Checklist& checklist, const SublistOptions& options = {});

  /// Whether both are the same checklist, not only alike.
  friend bool operator==(const Checklist&, const Checklist&) = default;

 private:
  friend struct detail::Access;
  std::shared_ptr<detail::ChecklistData> m_data;
};

}  // namespace raptaboard
