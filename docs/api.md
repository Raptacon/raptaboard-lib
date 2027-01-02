# The API

Status: **Python is written**, from preview 0.1.0a2. Its example below runs in
CI. **Java is written too**, from preview 0.1.0a3, and CI compiles its example. **So is C++**,
from preview 0.1.0a4.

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
    var speed = rb.publish("Shooter/speed", shooter::getSpeed).unit("rpm");

    var page = new Page("flywheel", "Flywheel");
    page.row(graph(speed, line(SETPOINT, "Wanted")).title("Speed").size(6, 3), gauge(speed, 0, 6000));
    page.row(slider(SETPOINT, 0, 6000));
    page.deck(step(SETPOINT, 100), step(SETPOINT, -100));
    page.control("Spin at the setpoint", motion(shooter.followSetpoint()), A, 60);
    rb.add(page);

    var list = new Checklist("after-match", "After match").when(When.MATCH);
    list.confirm("look", "Nothing loose or bent");
    list.enter("battery", "Battery's resting voltage").unit("V").range(0, 15);
    list.watch("beam", "Block the feeder's beam", beamBreak(feeder::isBlocked))
        .ask("Does it show broken?");
    list.run("spin", "Spin to 2000 rpm", motion(shooter.spinAt(2000)), A, 20)
        .check(within(shooter::getSpeed, 2000, 50))
        .ask("Did the speed settle?") // It spins on until A is let go, so there's time to look.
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
import commands2
from wpilib import Gamepad

from raptaboardlib import (
    Checklist, Page, Raptaboard, beam_break, chooser, controller_button, gauge, graph, line, slider, step, within,
)

SETPOINT = "/Tunables/Shooter/setpoint"
A = controller_button(0, Gamepad.Button.FACE_DOWN)


class Robot(commands2.TimedCommandRobot):
    def __init__(self) -> None:
        super().__init__()
        self.shooter = Shooter()
        self.feeder = Feeder()
        self.rb = Raptaboard()
        speed = self.rb.publish("Shooter/speed", self.shooter.speed, unit="rpm")

        page = Page("flywheel", "Flywheel")
        page.row(graph(speed, line(SETPOINT, "Wanted"), title="Speed", size=(6, 3)), gauge(speed, 0, 6000))
        page.row(slider(SETPOINT, 0, 6000))
        page.deck(step(SETPOINT, 100), step(SETPOINT, -100))
        page.control("Spin at the setpoint", self.shooter.follow_setpoint(), button=A, limit_s=60)
        self.rb.add(page)

        after_match = Checklist("after-match", "After match", when="match")
        after_match.confirm("look", "Nothing loose or bent")
        after_match.enter("battery", "Battery's resting voltage", unit="V", low=0, high=15)
        after_match.watch("beam", "Block the feeder's beam", beam_break(self.feeder.blocked), ask="Does it show broken?")
        after_match.run("spin", "Spin to 2000 rpm", self.shooter.spin_at(2000), button=A, limit_s=20,
                        check=within(self.shooter.speed, 2000, tolerance=50),
                        ask="Did the speed settle?",  # It spins on until A is let go, so there's time to look.
                        page=page)
        self.rb.add(after_match)

        self.rb.menu("Auto", chooser("/Tunables/Auto mode"))

    def robot_periodic(self) -> None:
        self.rb.update()
```

### C++

```cpp
#include <raptaboard/CommandsV2.hpp>
#include <raptaboard/Raptaboard.hpp>

using namespace raptaboard;

constexpr auto SETPOINT = "/Tunables/Shooter/setpoint";

Robot::Robot() {
  const ControllerButton a{0, Button::FACE_DOWN};
  auto speed = rb.Publish("Shooter/speed", [this] { return shooter.GetSpeed(); }, {.unit = "rpm"});

  Page page{"flywheel", "Flywheel"};
  page.Row(Graph({speed, Line(SETPOINT, "Wanted")}, {.title = "Speed", .size = {6, 3}}), Gauge(speed, 0, 6000));
  page.Row(Slider(SETPOINT, 0, 6000));
  page.Deck(Step(SETPOINT, 100), Step(SETPOINT, -100));
  page.Control("Spin at the setpoint", shooter.FollowSetpoint(), a, 60_s);

  Checklist list{"after-match", "After match", {.when = When::MATCH}};
  list.Confirm("look", "Nothing loose or bent");
  list.Enter("battery", "Battery's resting voltage", {.unit = "V", .low = 0, .high = 15});
  list.Watch("beam", "Block the feeder's beam", BeamBreak([this] { return feeder.IsBlocked(); }),
             {.ask = "Does it show broken?"});
  list.Run("spin", "Spin to 2000 rpm", shooter.SpinAt(2000), a, 5_s,
           {.check = Within([this] { return shooter.GetSpeed(); }, 2000, 50), .page = page});

  rb.Add(page);
  rb.Add(list);
  rb.Menu("Auto", Chooser("/Tunables/Auto mode"));
}

void Robot::RobotPeriodic() {
  wpi::cmd::CommandScheduler::GetInstance().Run();
  rb.Update();
}
```

Here `rb` is a `Raptaboard` in the robot's class. Declare it after the subsystems.

A `Page` or `Checklist` can be copied, and the copy is the same page: no `std::move`, pointers or references to think about.

## Everything on `Raptaboard`

Python names; Java has `openPage`, C++ `OpenPage`, and so on.

| | |
| --- | --- |
| `add(page_or_list)` | check it and send it. Adding a changed page again updates it |
| `remove(page)` | take a page back, such as when its test ends |
| `publish(name, function, unit=)` | send what a function returns, on every `update` ([below](#publishing-a-value)) |
| `menu(title, item)`, `remove_menu(title)` | a menu, checkbox or label at the top of the window |
| `select_tab(tab)` | show a tab, by name or number, or a `Page`. From ElasticLib |
| `send_notification(notification)` | a message over the dashboard. From ElasticLib |
| `select_deck_tab(tab)` | choose the Stream Deck's tab |
| `offer(checklist)` | suggest a checklist, after a match for example |
| `open_page` | the page raptaboard shows now |
| `run` | the checklist run so far, with its answers |
| `update()` | once per loop |

Two of these come from Elastic's library: see [Coming from Elastic](#coming-from-elastic).

Before, in robot-2027's `raptaboard_robot`: `Checkout().add(list)`, `checkout.periodic()`, `page.publish()`, `page.withdraw()`, `page.show()` (now `select_tab(page)`),
`menu_add(...)` and `menu_remove(...)`. The widgets, keys, checks and steps keep their names.

In C++ every option goes in braces at the end: `rb.Menu("Auto", Chooser("/Tunables/Auto mode", {.hint = "What autonomous runs", .row = 2}))`.

In Java a menu's options are chained, as everywhere: `rb.menu("Auto", chooser("/Tunables/Auto mode").hint("What autonomous runs").row(2))`.

**Names that differ in Java:** `switch` is a word of the language's own, so that widget is `toggleSwitch`. A choice of keys is
`choices(SETPOINT, choice("Slow", 1000), choice("Fast", 4000))`. Any other raptaboard setting is `.setting("low_below", 11.0)`.

**In C++** names start with a capital: `ToggleSwitch`, `BeamBreak`. A choice of keys is `Choices(SETPOINT, {{"Slow", 1000}, {"Fast", 4000}})`, and other
settings are `.settings = {{"low_below", 11.0}}`.

**Which code the robot has** is in every checklist's report. Python finds the git commit by itself, and so do Java and C++ in the simulator. WPILib saves no
commit with a Java or C++ deploy, so for a robot, copy the block that does it from an example robot's `build.gradle`
([Java](https://github.com/Raptacon/raptaboard-lib/blob/main/examples/java/starter/build.gradle),
[C++](https://github.com/Raptacon/raptaboard-lib/blob/main/examples/cpp/starter/build.gradle)). Nothing needs it: without it, the report just doesn't say.
`new Raptaboard("v1.2")` gives a version of your own.

## Publishing a value

```java
var speed = rb.publish("Shooter/speed", shooter::getSpeed).unit("rpm");
page.row(gauge(speed, 0, 6000));
```

- **Values go from the robot to the dashboard.** `shooter::getSpeed` is Java for "this method, to call later". Every `rb.update()` calls it and sends the
  result to NetworkTables, under the name given.
- **`speed` isn't the number.** It says which topic to show, for widgets. Robot code that wants the number calls `shooter.getSpeed()`, as always.
- **It goes through WPILib's telemetry,** so the topic is `/Telemetry/Shooter/speed`, and the value is in the robot's log too when that is on. It can be a
  number, a boolean, text, a WPILib type such as a `Pose2d`, or a list of one of those.
- **WPILib's units in C++:** WPILib's telemetry sends them in SI units, so `20_tps` arrives as 125.7 radians per second. To show turns, return
  `speed.value()` and give `{.unit = "tps"}`.
- **A topic that's there already** needs none of this: give a widget its path, such as `"/Telemetry/Shooter/speed"`.

## Building steps and widgets first

The short way adds a step and sets its options in one go. A step can also be made first, changed, and then added, which suits loops
and helper methods. Both give the same step. The same goes for widgets.

```java
list.watch("beam", "Block the feeder's beam", beamBreak(feeder::isBlocked)).ask("Does it show broken?");

// or
var beam = Step.watch("beam", "Block the feeder's beam", beamBreak(feeder::isBlocked));
beam.ask("Does it show broken?");
if (practiceBot) {
  beam.text("The sensor is behind the left plate.");
}
list.add(beam);
```

Python has only the short way: with keywords, a loop or an `if` can pick an option's value before the call. Its widgets are values, so they can be made first.
C++ is like Python: an option struct such as `WatchOptions` can be made and changed before the call.

`rb.add(list)` is what checks everything and sends it. After changing a list or page later, add it again.

## Controllers

Buttons are WPILib's own, for a step, a page's control, or a hint about a button the robot code has bound itself:

```python
A = controller_button(self.driver, Gamepad.Button.FACE_DOWN, name="driver")
page.hint("Run the intake", Gamepad.Button.FACE_RIGHT, controller=self.driver, how="hold")
page.hint("Drive", Gamepad.Axis.LEFT_Y, controller=self.driver)
```

The controller is its number in the Driver Station, or any of WPILib's controller objects, such as a `CommandXboxController`. `Gamepad.Button` names a
button by its place, so it's the same for every make of controller. A hint takes an axis for a stick or trigger.

In Java the options are chained:

```java
var a = ControllerButton.of(driver, Button.FACE_DOWN).name("driver");
page.hint("Run the intake", Button.FACE_RIGHT, driver).name("driver").how(Hint.How.HOLD);
```

There the controller is its number, or one such as a `Gamepad`. A command controller has one of those inside: give `driver.getHID().getHID()`.

In C++ it's any of them, command controllers too:

```cpp
const ControllerButton a{driver, Button::FACE_DOWN, {.name = "driver"}};
page.Hint("Run the intake", Button::FACE_RIGHT, driver, {.how = How::HOLD, .name = "driver"});
```

## Time

As WPILib does it: `withTimeout` takes the same types.

| | A time limit | Also |
| --- | --- | --- |
| Java | `5` (seconds) | a WPILib `Time`: `Seconds.of(5)`, `Milliseconds.of(500)` |
| Python | `limit_s=5` (seconds) | |
| C++ | `5_s` | any of WPILib's time units: `500_ms` |

The option is called `limit` in every language. A plain number is always seconds. Python adds `_s` to the name because its numbers can't carry a unit;
RobotPy's own times are plain seconds too. ElasticLib's `displayTime` stays in milliseconds, as it is there.

## Coming from Elastic

[ElasticLib](https://github.com/Gold872/elastic_dashboard/tree/main/elasticlib) is the robot library of the Elastic dashboard, which 58% of teams
used in 2026: one file to copy into a project, for notifications and choosing a tab. This library has all of it, **with the same names, defaults and behavior.**

| | Java | Python | C++ |
| --- | --- | --- | --- |
| Choose a tab | `selectTab(String)`, `selectTab(int)` | `select_tab(name)`, `select_tab_index(n)` | `SelectTab(name)`, `SelectTab(n)` |
| Send a message | `sendNotification(Notification)` | `send_notification(Notification)` | `SendNotification(Notification)` |
| The message | `Notification`, with every constructor, setter and `with…` method | `Notification(level, title, description, display_time, width, height)` | `Notification{.level, .title, .description, .displayTime, .width, .height}` |
| Its level | `NotificationLevel.INFO`, `WARNING`, `ERROR` | the same | the same |

**Code that uses ElasticLib changes one line,** the import, and deletes the copied file. The calls stay as they are:

| | Before | After |
| --- | --- | --- |
| Java | `import first.robot.util.Elastic;` | `import io.github.raptacon.raptaboard.Elastic;` |
| Python | `import elasticlib` | `from raptaboardlib import elasticlib` |
| C++ | `#include "elasticlib.h"` | `#include <raptaboard/elasticlib.h>` |

```java
Elastic.selectTab("Climb");
Elastic.sendNotification(new Elastic.Notification(
    Elastic.NotificationLevel.WARNING, "Battery low", "Change it before the next match"));
```

New code can use the same two calls on `Raptaboard` (`rb.selectTab("Climb")`), with the same `Notification`. raptaboard's one addition there is that
`selectTab` also takes a `Page`.

**What stays the same underneath**

- **Topics:** `/Elastic/SelectedTab` and `/Elastic/RobotNotifications`, sending repeats too, so asking for the same tab twice counts twice.
- **Defaults:** `INFO`, 3000 ms, 350 wide, and a height of -1, which fits the text. A time of 0 stays until it's closed.
- **A tab "name" that's a number** is the tab's place, counted from 0.
- **The kinds of number in the JSON:** Elastic's code reads `displayTime` only as a whole number (`3000`), and `width` and `height` only with a decimal point
  (`350.0`). Otherwise it uses the default, so the library always writes them that way.

**With the Elastic dashboard:** both calls work there too. Pages, checklists and menus are raptaboard's: in Elastic they don't show, and do no harm. So a team can
use this library whichever dashboard is open.

**Python on RobotPy 2027:** Elastic's own `elasticlib.py` doesn't run there yet (tried 2026-12-31 on 2027.1.0b1: `NetworkTableInstance` has no `getDefault`). Ours does.

## Motors

`run` steps and `page.control` move motors. The library decides when they may, and no option turns these rules off:

- the robot is enabled in Utility mode, with no FMS connected;
- a person holds a controller button, which the robot reads itself (or pressed it once, for a toggle);
- a time limit, which has to be given;
- while the step or page is up, nothing else can use its subsystems.

The last one needs a command framework, so motors come from a separate part: `commandsv2` in Java, `CommandsV2.hpp` in
C++. In Java `motion(command)` hands a command to the library. Python and C++ take the command itself. A project without Commands v2 can use everything else.

| | Python | Java | C++ |
| --- | --- | --- | --- |
| One press starts it, the next stops it | `toggle=True` | `.toggle()` on the step or control | `{.toggle = true}` |
| Something that runs while the button isn't held, such as an arm's hold | `idle=command`, `page.idle(command)` | `.idle(motion(command))`, `page.idle(motion(command))` | `{.idle = command}`, `page.Idle(command)` |
| Keep other subsystems still too, as many as needed | `also_own=[intake, arm]` | `motion(command, intake, arm)` | `Motion(command, &intake, &arm)` |

A step or page takes over only its commands' own subsystems. **Every other subsystem goes on as your robot code has it in Utility mode,** with its default
command, so a stick that moves one still does. Name it as above to keep it still, or let your sticks and buttons work only in Teleop.

If `update()` stops being called, the motors stop.

## Your own checks

[The test toolbox](toolbox.md) (proposed) has parts to build one from. This is for what they don't cover.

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

In Java and C++ it's a function asked once per loop:

```java
Check warm = () -> look -> {
  double now = motor.getTemperature();
  if (now >= 30) return Progress.pass(now + " °C");
  if (look.last()) return Progress.fail(now + " °C", "It never warmed up");
  return Progress.waiting("Waiting for the motor to warm up");
};
```

```cpp
Check warm{[this] {
  return [this](const Look& look) {
    auto now = std::format("{:.0f} °C", motor.GetTemperature());
    if (motor.GetTemperature() >= 30) return Progress::Pass(now);
    if (look.last) return Progress::Fail(now, "It never warmed up");
    return Progress::Waiting("Waiting for the motor to warm up");
  };
}};
```

The outer function runs when the step opens, so each try starts fresh.

## When something goes wrong

**A page or checklist that can't be right** is an ordinary error, everywhere: a misspelled setting, two widgets on top of each other, the same id
twice. It's the same every time the code starts, so the simulator and the tests find it before the robot does. Nothing guards against skipping them.

**One of the robot's own functions that fails while it runs** is different: a sensor that can't be read, or a loose CAN wire, may happen only on the robot. That
must not stop it at an event.

| What fails | In tests and the simulator | On a robot |
| --- | --- | --- |
| A function given to `publish` | stops the program with the error | nothing is sent until it works again |
| A step's check, or its command | the same | the step fails, and its motors stop |
| The command of a page's button | the same | its motors stop, until the button is pressed again |

On a robot each one gives a WPILib alert, which any dashboard's alerts widget shows, such as `Value "Shooter/speed" fails: OSError: CAN timeout`, and a message in the
Driver Station. The alert goes away once it works again.

## Settled in review

2026-12-31, on the first version of this page:

1. `value(...)` is now `publish(...)`, as it was easy to take for something to read, and `getRpm` for a unit. Units have an option of their own.
2. Chained options stay. Making a step first, changing it and adding it works too.
3. ~~A broken page or list is left out on a robot, always with a message.~~ Changed on #8: it's an error there too, as tests find it first.
   Only what fails while running is handled on a robot.
4. Java takes seconds or WPILib's `Time`.
