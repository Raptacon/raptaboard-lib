#include "Dashboard.hpp"

#include <raptaboard/CommandsV2.hpp>
#include <wpi/driverstation/RobotState.hpp>
#include <wpi/hardware/bus/CANPort.hpp>

using namespace raptaboard;

static constexpr auto SETPOINT = "/Tunables/Flywheel/setpoint";

static ControllerButton A() { return {dashboard::OPERATOR, Button::FACE_DOWN}; }

Page dashboard::FlywheelPage(Raptaboard& rb, Flywheel& flywheel,
                             Feeder& feeder) {
  auto speed = rb.Publish("Flywheel/speed", [&] { return flywheel.GetSpeed(); },
                          {.unit = "rpm"});
  auto feeding =
      rb.Publish("Feeder/running", [&] { return feeder.IsRunning(); });

  Page page{"flywheel", "Flywheel"};
  page.Row(Graph({speed, Line(SETPOINT, "Wanted")},
                 {.title = "Speed", .size = {6, 3}}),
           Gauge(speed, 0, 6000));
  page.Row(Slider(SETPOINT, 0, 6000, {.title = "Wanted speed"}),
           Light(feeding, {.title = "Feeder"}));
  page.Deck(Choices(SETPOINT, {{"Slow", 1000}, {"Fast", 4000}}),
            Step(SETPOINT, 100, 0, 6000), Step(SETPOINT, -100, 0, 6000));
  // Only in Utility mode, and only while A is held. The library sees to both.
  page.Control("Spin at the wanted speed", flywheel.FollowSetpoint(), A(),
               60_s);
  // This one is the robot's own button, bound in Robot.cpp. The page only says
  // what it does.
  page.Hint("Feed a ball", Button::RIGHT_BUMPER, OPERATOR, {.how = How::HOLD});
  return page;
}

Checklist dashboard::FeederList(Feeder& feeder) {
  Checklist list{"feeder", "Feeder", {.when = When::REPAIR}};
  list.Watch("beam", "Block the feeder's beam",
             BeamBreak([&] { return feeder.IsBlocked(); }),
             {.ask = "Does the light say broken?",
              .text = "Put a hand in the feeder, and take it out again."});
  // Any new error on the bus fails it. The operator says when they're done.
  list.Watch("wires", "Move the feeder's CAN wires",
             CanWiring({wpi::CANPort::CAN_S0}),
             {.ask = "Did you move them all?",
              .text = "One section at a time, and the plugs."});
  list.Run("feed", "Run the feeder", feeder.Feed(), A(), 10_s,
           {.ask = "Do the wheels turn inwards?"});
  return list;
}

Checklist dashboard::AfterMatchList(Flywheel& flywheel, const Checklist& feeder,
                                    const Page& page) {
  Checklist list{
      "after-match",
      "After a match",
      {.when = When::MATCH, .text = "Put the robot on its stand first."}};
  list.Enter("battery", "Battery's resting voltage",
             {.unit = "V", .low = 0, .high = 15});
  list.Confirm("bumpers", "Bumpers are tight",
               {.text = "Pull on each corner."});
  list.Sublist(feeder);
  list.Watch("enable", "Enable the robot in Utility mode",
             Seen(wpi::RobotState::IsUtilityEnabled));
  // With a question, it spins on after the check has passed, until A is let
  // go: time to look at the graph.
  list.Run("spin", "Spin the flywheel to 2000 rpm", flywheel.SpinAt(2000), A(),
           20_s,
           {.check = Within([&] { return flywheel.GetSpeed(); }, 2000, 50,
                            {.forTime = 1_s, .unit = "rpm"}),
            .ask = "Did the speed settle at 2000 rpm without swinging?",
            .page = page});
  return list;
}

void dashboard::AddMenus(Raptaboard& rb) {
  rb.Menu("Auto", Chooser("/Tunables/Auto", {.hint = "What autonomous runs"}));
  rb.Menu("Slow driving", Checkbox("/Tunables/Slow driving"));
}
