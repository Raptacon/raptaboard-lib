# The test toolbox

Parts for building robot tests: is the sensor working, is a wire loose, does the arm reach both ends. Most tests are one line. When one line isn't
enough, the same test can be built from its parts and changed.

- **Nothing is judged unless you ask.** A beam break test looks for a beam that breaks and clears. If it should also fail on a flickering signal, you say so,
  with your numbers.
- **Each part does one thing,** and every part joins the others the same way.
- **A failure says which part failed,** and what it saw: `CAN_S1: error count up 24`.

The examples are in Python. [All three languages](#in-all-three-languages) are further down.

## One line for the usual tests

Each is a check for a checklist's `watch` step:

```python
pit.watch("beam", "Block the feeder's beam", beam_break(feeder.blocked), ask="Does it show broken?")
```

| Test | Passes when |
| --- | --- |
| `triggered(sensor)` | the sensor is triggered: a switch, a beam, a Hall effect sensor |
| `triggered_for(sensor, 0.2)` | it's triggered for 0.2 s without a break |
| `triggered_and_released(sensor)` | it's triggered, and then released again |
| `beam_break(beam)`, `pressed(switch)` | the same as `triggered_and_released`, in the words of a beam or a switch |
| `moved(position, at_least=0.5)` | it moved far enough, either way |
| `through_range(angle, 0, 90)` | it has been to both ends of its range, in either order |
| `within(speed, 3000, tolerance=50)` | it stays close to a target for `for_s`, 0.5 s unless you say otherwise |
| `seen(condition)` | a function of yours is true |
| `can_wiring(CAN_S0, CAN_S1)` | the buses had no new errors while someone moved the wires |
| `sensor_wiring(switch)` | the sensor didn't change while someone moved its wires |

### Normally open, normally closed

Use either, and give the sensor as it is: `triggered(switch.get)`. What it reads when the step opens is released, and the other is triggered. So nobody
has a switch's direction to get wrong, but the sensor does have to be released when the step opens. To be sure of that, say when it's clear:

```python
start_from_cleared(beam_break(feeder.blocked), lambda: not feeder.blocked(), "Take everything out of the feeder")
```

The step then waits with that message, or "Clear the sensor first", and the check begins once it's clear.

- **A stuck sensor or a cut wire** never changes, so the step doesn't pass. Give it a limit, or the operator fails it.
- **These don't tell you that the robot's code has the direction right.** The step's question can: `ask="Does the dashboard say the arm is at the top?"`.

### Your own words

```python
triggered_and_released(
    top_limit, title="Top limit", on="at the top", off="away",
    trigger="Push the elevator to the top", hold="Keep it there", release="Now let it down",
)
```

`title`, `on` and `off` are for the light on the step. The others tell the operator what to do. Leave out any of them. `beam_break` and `pressed` are only
this, with their own words.

## What they're made of

| Kind | Its job | Parts |
| --- | --- | --- |
| **Signal** | what to read | any function of yours |
| **Filter** | cleans up a signal | `debounced` |
| **Check** | decides when it worked | `triggered`, `triggered_for`, `triggered_and_released`, `moved`, `through_range`, `within`, `seen` |
| **Guard** | says what must not happen meanwhile | `no_flicker`, `no_change`, `no_dropouts`, `no_can_errors`, `no_increase` |

Three parts join them:

- **`check_while(check, guard, ...)`** passes when the check does. It fails at once if a guard sees something wrong first.
- **`start_from_cleared(check, cleared, "What to do")`** begins the check once a function of yours says it's clear.
- **`watch_until_done(guard, ...)`** has no check. It goes on until the operator answers the step's question, with no time limit. What a guard saw is
  shown right away, and it keeps counting, so the operator can go back and find the spot. Its step needs an `ask`: without one it's a mistake in the list,
  reported when the list is added.

**Failures latch.** Once a guard has seen something wrong, the step fails, even if all is well again a moment later. One short dropout is enough. To clear it,
fix the cause and try the step again.

The one-line tests for wiring and CAN are short for these:

| One line | The same, from parts |
| --- | --- |
| `can_wiring(CAN_S0, CAN_S1)` | `watch_until_done(no_can_errors(CAN_S0, CAN_S1))` |
| `sensor_wiring(switch)` | `watch_until_done(no_change(switch, "The sensor"))`, with a light that shows the sensor |

### The filter

`debounced(signal, 0.05)` changes only once the signal has kept its new value for 0.05 s, both ways. It's WPILib's `Debouncer`. It takes a signal and gives
one back, so it goes anywhere a signal does.

### Guards

| Guard | Fails on |
| --- | --- |
| `no_flicker(signal, changes=6, within_s=1)` | that many changes in that time. Both numbers are yours to give |
| `no_change(signal, "The switch")` | a signal that changes from what it read at first: how often, and for how long at most |
| `no_dropouts(signal, "The feeder")` | a signal that goes false even once, such as whether a device answers, or is false at first. It counts the same way |
| `no_can_errors(CAN_S0, ...)` | new packet errors (sent or received), or the bus shutting itself off, on any of these buses |
| `no_increase("CANivore errors", count)` | a count of yours that goes up, such as the errors of a bus that WPILib doesn't know |

Three of them watch a signal. Which one depends on what the signal should do during the step:

| During the step | Guard | One change fails it |
| --- | --- | --- |
| someone triggers the sensor, and it shouldn't chatter | `no_flicker` | no, only too many too fast |
| it should stay true the whole time, as a device's connection does | `no_dropouts` | yes, and so does being false at first |
| nobody touches it, so it should stay as it is, whichever way it reads | `no_change` | yes |

Guards compare with the moment the step opened, so old errors don't count. A count that goes down and up again counts from the lower number.

## Cookbook

**Break beam.** Little can go wrong, so the plain test does:

```python
beam_break(beam)
```

**Contact switch.** Its contacts bounce. Skip the bouncing, and decide for yourself whether bouncing is a fault:

```python
pressed(debounced(switch, 0.05))
check_while(pressed(debounced(switch, 0.05)), no_flicker(switch, changes=10, within_s=0.5))
```

The guard reads the switch itself, as the filter would hide the flickering.

**Magnetic limit, or any Hall effect sensor.** Nobody presses it, so the step says what to move:

```python
pit.watch("top", "Push the elevator to the top, then let it down", triggered_and_released(top_limit), ask="Was it at the top?")
```

**An arm's range of motion.** Move it by hand from one end to the other. The step shows the lowest and highest position so far, so a stuck arm or an
encoder that counts the wrong way shows:

```python
pit.watch("arm", "Move the arm all the way up, then down", through_range(arm.angle, 5, 85, unit="°"))
```

The position is any function: a quadrature encoder on the robot's inputs, or the one in a motor controller. Give ends a little inside the real ones.
An encoder that counts from where it was switched on has to be zeroed first. If it isn't, `moved(position, at_least=80)` looks only at how far it went.

**CAN wiring.** Someone moves the wires, one section at a time. Any new error on any of the buses fails it, and the message names the bus:

```python
pit.watch("wires", "Move the CAN wires, one section at a time", can_wiring(CAN_S0, CAN_S1), ask="Moved them all?")
```

It goes by the counts WPILib has for each bus: errors in receiving and sending, and how often the bus shut itself off. How busy a bus is isn't an error.

**One CAN device's wires.** If its vendor's library can say whether it's answering now, that's a signal like any other:

```python
watch_until_done(no_can_errors(CAN_S0), no_dropouts(feeder.is_connected, "The feeder"))
```

**A normally closed switch's wires.** Nobody has to hold it. It's closed until it's triggered, and a broken wire opens it, so any change is the wire:

```python
pit.watch("limit-wires", "Move the limit switch's wires", sensor_wiring(limit), ask="Moved them all?")
```

**A normally open switch's wires.** It's open already, so a broken wire changes nothing, and this test would pass. Use `triggered_and_released` instead, or
keep the switch triggered while you move the wires.

**A bus that WPILib doesn't know,** such as a CANivore. Give a function that reads its error count from the vendor's library:

```python
watch_until_done(no_can_errors(CAN_S0), no_increase("CANivore errors", canivore_errors))
```

## What these can't see

- **Very short dropouts.** The robot looks once per loop, about every 20 ms. A wire that's loose for less can be missed.
- **Every single CAN error.** A bus's error count goes up with errors and down again with each message that goes well, so one error among much traffic
  can come and go between two looks. The count isn't a number of messages either: one failed message can add 8.
- **A device's old answer.** Some vendor functions give the last value they received, even with the device unplugged. Use one that says whether the device is
  answering *now*, with a short time-out: a loose wire only shows once the device's data is late.
- **Which wire or device it is.** An error count belongs to the whole bus.
- *Not tried on a robot yet:* how SystemCore's error counts behave with a loose wire. Pull one on purpose before you trust a pass.

## Parts of your own

A signal is any function, and [a check can be your own](api.md#your-own-checks). So can a guard. It starts fresh each time the step opens, and then
looks once per loop. It returns what's wrong, or nothing:

```python
def enough_battery(least):
    def begin():
        def look(now):
            volts = RobotController.get_battery_voltage()
            return f"Battery at {volts:.1f} V" if volts < least else ""
        return look
    return begin

check_while(within(shooter.speed, 3000, tolerance=50), enough_battery(10))
```

## In all three languages

Names follow each language, as everywhere in [the API](api.md).

```python
pit.watch("switch", "Press the switch", check_while(pressed(debounced(switch, 0.05)), no_flicker(switch, changes=10, within_s=0.5)))
pit.watch("wires", "Move the CAN wires", can_wiring(CANPort.CAN_S0, CANPort.CAN_S1), ask="Moved them all?")
pit.watch("arm", "Move the arm up and down", through_range(arm.angle, 5, 85, unit="°"))
```

```java
pit.watch("switch", "Press the switch", checkWhile(pressed(debounced(limit::get, 0.05)), noFlicker(limit::get, 10, 0.5)));
pit.watch("wires", "Move the CAN wires", canWiring(CANPort.CAN_S0, CANPort.CAN_S1)).ask("Moved them all?");
pit.watch("arm", "Move the arm up and down", throughRange(arm::getAngle, 5, 85).unit("°"));
```

```cpp
pit.Watch("switch", "Press the switch", CheckWhile(Pressed(Debounced(limit, 50_ms)), {NoFlicker(limit, 10, 500_ms)}));
pit.Watch("wires", "Move the CAN wires", CanWiring({wpi::CANPort::CAN_S0, wpi::CANPort::CAN_S1}), {.ask = "Moved them all?"});
pit.Watch("arm", "Move the arm up and down", ThroughRange([&] { return arm.GetAngle(); }, 5, 85, {.unit = "°"}));
```

Times are seconds in Python, seconds or a WPILib `Time` in Java, and WPILib's units in C++.

## Later

- **A list of CAN devices:** go through each one, and check that it answers and has no errors of its own. It needs something from each vendor's library,
  so it's for a later version.

What other teams do, and where this comes from: 6328 and others
[alert on CAN errors](https://github.com/Mechanical-Advantage/RobotCode2025Public/blob/main/src/main/java/org/littletonrobotics/frc2025/Robot.java) during a match; CTRE says to
[shake the wiring in sections](https://v6.docs.ctr-electronics.com/en/2025/docs/troubleshooting/canbus-troubleshooting.html) and watch the devices' lights; and WPILib explains
[how a broken wire reads](https://docs.wpilib.org/en/2024/docs/hardware/sensors/proximity-switches.html) on each kind of switch.
