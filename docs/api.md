# The API

Status: **a proposal to review.** None of this can be installed yet, and the code here hasn't been compiled.

## The idea

- **One object.** `Raptaboard` is made once in the robot's constructor and updated once per loop. Everything goes through it, so
  there's no hidden state, and a test can make its own.
- **Describe, then add.** A `Page` or `Checklist` is a plain description. `add` checks it and sends it.
- **The same words in every language,** and in raptaboard's format: `confirm`, `watch`, `run`, `enter`, `sublist`. Options follow each
  language's habits: keywords in Python, chained methods in Java, option structs in C++.
- **Easy things are short, and nothing is out of reach:**

| Level | For | What |
| --- | --- | --- |
| 1 | most pages and lists | `graph`, `slider`, `beam_break`, `within`, `page.row(...)` |
| 2 | adjusting them | options: title, size, limits, questions, who decides |
| 3 | everything else | `widget("Any Type", topic, ...)`, a tab arranged in raptaboard and loaded from a file, your own checks |

## The same robot three times

A page to spin a flywheel, and a checklist for after a match.

### Java

```java
import static io.github.raptacon.raptaboard.Checks.*;
import static io.github.raptacon.raptaboard.Widgets.*;
import static io.github.raptacon.raptaboard.commandsv2.Motions.motion;

public class Robot extends TimedRobot {
  private static final String SETPOINT = "/Tunables/Shooter/setpoint";
  private static final ControllerButton A = ControllerButton.of(0, Button.FACE_DOWN);

  private final Shooter shooter = new Shooter();
  private final Feeder feeder = new Feeder();
  private final Raptaboard rb = new Raptaboard();

  public Robot() {
    var rpm = rb.value("Shooter/rpm", shooter::getRpm);

    var page = new Page("flywheel", "Flywheel");
    page.row(graph(rpm, line(SETPOINT, "Wanted")).title("Speed").size(6, 3), gauge(rpm, 0, 6000));
    page.row(slider(SETPOINT, 0, 6000));
    page.deck(step(SETPOINT, 100), step(SETPOINT, -100));
    page.control("Spin at the setpoint", motion(shooter.followSetpoint()), A, 60);
    rb.add(page);

    var list = new Checklist("after-match", "After match").when(When.MATCH);
    list.confirm("look", "Nothing loose or bent");
    list.enter("battery", "Battery's resting voltage").unit("V").range(0, 15);
    list.watch("beam", "Block the feeder's beam", beamBreak(feeder::isBlocked))
        .ask("Does it show broken?");
    list.run("spin", "Spin to 2000 rpm", motion(shooter.spinAt(2000)), A, 5)
        .check(within(shooter::getRpm, 2000, 50))
        .page(page);
    rb.add(list);

    rb.menu("Auto", chooser("/Tunables/Auto mode"));
  }

  @Override
  public void robotPeriodic() {
    CommandScheduler.getInstance().run();
    rb.update();
  }
}
```

### Python

```python
from raptaboardlib import (
    Checklist, Page, Raptaboard, beam_break, chooser, controller_button, gauge, graph, line, slider, step, within,
)

SETPOINT = "/Tunables/Shooter/setpoint"
A = controller_button(0, "face_down")


class Robot(commands2.TimedCommandRobot):
    def __init__(self) -> None:
        super().__init__()
        self.shooter = Shooter()
        self.feeder = Feeder()
        self.rb = Raptaboard()
        rpm = self.rb.value("Shooter/rpm", self.shooter.rpm)

        page = Page("flywheel", "Flywheel")
        page.row(graph(rpm, line(SETPOINT, "Wanted"), title="Speed", size=(6, 3)), gauge(rpm, 0, 6000))
        page.row(slider(SETPOINT, 0, 6000))
        page.deck(step(SETPOINT, 100), step(SETPOINT, -100))
        page.control("Spin at the setpoint", self.shooter.follow_setpoint(), button=A, limit_s=60)
        self.rb.add(page)

        after_match = Checklist("after-match", "After match", when="match")
        after_match.confirm("look", "Nothing loose or bent")
        after_match.enter("battery", "Battery's resting voltage", unit="V", low=0, high=15)
        after_match.watch("beam", "Block the feeder's beam", beam_break(self.feeder.blocked), ask="Does it show broken?")
        after_match.run("spin", "Spin to 2000 rpm", self.shooter.spin_at(2000), button=A, limit_s=5,
                        check=within(self.shooter.rpm, 2000, tolerance=50), page=page)
        self.rb.add(after_match)

        self.rb.menu("Auto", chooser("/Tunables/Auto mode"))

    def robot_periodic(self) -> None:
        self.rb.update()
```

### C++

```cpp
#include <raptaboard/Raptaboard.hpp>
#include <raptaboard/CommandsV2.hpp>

using namespace raptaboard;
using namespace wpi::units::literals;

constexpr auto SETPOINT = "/Tunables/Shooter/setpoint";

Robot::Robot() {
  const auto a = ControllerButton{0, Button::FACE_DOWN};
  auto rpm = rb.Value("Shooter/rpm", [this] { return shooter.GetRpm(); });

  Page page{"flywheel", "Flywheel"};
  page.Row(Graph({rpm, Line(SETPOINT, "Wanted")}, {.title = "Speed", .size = {6, 3}}), Gauge(rpm, 0, 6000));
  page.Row(Slider(SETPOINT, 0, 6000));
  page.Deck(Step(SETPOINT, 100), Step(SETPOINT, -100));
  page.Control("Spin at the setpoint", Motion(shooter.FollowSetpoint()), a, 60_s);

  Checklist list{"after-match", "After match", {.when = When::MATCH}};
  list.Confirm("look", "Nothing loose or bent");
  list.Enter("battery", "Battery's resting voltage", {.unit = "V", .low = 0, .high = 15});
  list.Watch("beam", "Block the feeder's beam", BeamBreak([this] { return feeder.IsBlocked(); }),
             {.ask = "Does it show broken?"});
  list.Run("spin", "Spin to 2000 rpm", Motion(shooter.SpinAt(2000)), a, 5_s,
           {.check = Within([this] { return shooter.GetRpm(); }, 2000, 50), .page = page.Id()});

  rb.Add(std::move(page));
  rb.Add(std::move(list));
  rb.Menu("Auto", Chooser("/Tunables/Auto mode"));
}

void Robot::RobotPeriodic() {
  wpi::cmd::CommandScheduler::GetInstance().Run();
  rb.Update();
}
```

## Everything on `Raptaboard`

Python names; Java has `openPage`, C++ `OpenPage`, and so on.

| | |
| --- | --- |
| `add(page_or_list)` | check it and send it. Adding a changed page again updates it |
| `remove(page)` | take a page back, such as when its test ends |
| `value(name, function)` | publish what a function returns, on every `update`. Gives a topic to use in any widget |
| `menu(title, item)`, `remove_menu(title)` | a menu, checkbox or label at the top of the window |
| `show(page_or_tab)` | open a page, or a tab by name |
| `show_deck(tab)` | choose the Stream Deck's tab |
| `notify(title, text, level=...)` | a message over the dashboard |
| `offer(checklist)` | suggest a checklist, after a match for example |
| `open_page` | the page raptaboard shows now |
| `run` | the checklist run so far, with its answers |
| `update()` | once per loop |

`show` and `notify` use the topics Elastic does, so teams don't also need ElasticLib.

Before, in robot-2027's `raptaboard_robot`: `Checkout().add(list)`, `checkout.periodic()`, `page.publish()`, `page.withdraw()`, `page.show()`,
`menu_add(...)` and `menu_remove(...)`. The widgets, keys, checks and steps keep their names.

## Motors

`run` steps and `page.control` move motors. The library decides when they may, and no option turns these rules off:

- the robot is enabled in Utility mode, with no FMS connected;
- a person holds a controller button, which the robot reads itself (or pressed it once, for a toggle);
- a time limit, which has to be given;
- while the step or page is up, nothing else can use its subsystems.

The last one needs a command framework, so motors come from a separate part: `commandsv2` in Java, `CommandsV2.hpp` in
C++. `motion(command)` hands a command to the library. Python takes the command itself. A project without Commands v2 can use everything else.

If `update()` stops being called, the motors stop.

## Your own checks

A check looks at the robot once per loop until it knows. In Python it's a generator, as today:

```python
def warm(motor):
    def watch(look):
        while motor.temperature() < 30:
            if look.last:
                return Found(False, f"{motor.temperature():.0f} °C", "It never warmed up")
            look = yield "Waiting for the motor to warm up"
        return Found(True, f"{motor.temperature():.0f} °C")
    return watch
```

Java and C++ have no generators, so there it's an object asked once per loop:

```java
Check warm = () -> look -> {
  double now = motor.getTemperature();
  if (now >= 30) return Progress.pass(now + " °C");
  if (look.last()) return Progress.fail(now + " °C", "It never warmed up");
  return Progress.waiting("Waiting for the motor to warm up");
};
```

The outer function runs when the step opens, so each try starts fresh.

## Mistakes

A misspelled setting, two widgets on top of each other, or a step with no question and no check:

- **in tests and the simulator** stop the program, saying what to fix;
- **on a robot** leave out only that page or list, with an alert saying why. A dashboard mistake must not stop a robot at an event.

This is new: `raptaboard_robot` always raises an error, on a robot too.

## Questions for review

1. Is `value("Shooter/rpm", shooter::getRpm)` clear? The name is needed because a function doesn't have one to use for the topic.
2. Java's options are chained after the step is added (`list.watch(...).ask(...)`), so there's no `.build()` to forget. The button and time
   limit are ordinary arguments, so leaving them out doesn't compile. Is that easy enough to read?
3. Is leaving out a broken page on a real robot right, or should it always stop?
4. Time is plain seconds in Python and Java and `wpi::units` in C++. Should Java take WPILib's `Time` as well?
