# The test toolbox

Status: **proposed, 2027-01-01, for review.** `beam_break`, `pressed`, `moved`, `within` and `seen` exist today. The rest isn't written yet.

Parts for building robot tests: is the sensor working, is a wire loose, is every CAN device there. Most tests are one line. When one line isn't
enough, the same test can be built from its parts and changed.

- **Nothing is judged unless you ask.** A beam break test looks for a beam that breaks and clears. If it should also fail on a flickering signal, you say so,
  with your numbers.
- **Each part does one thing,** and every part joins the others the same way.
- **A failure says which part failed,** and what it saw: `CAN_S1: 3 new errors`.

The examples are in Python. [All three languages](#in-all-three-languages) are further down.

## One line for the usual tests

Each is a check for a checklist's `watch` step:

```python
pit.watch("beam", "Block the feeder's beam", beam_break(feeder.blocked), ask="Does it show broken?")
```

| Test | Passes when |
| --- | --- |
| `beam_break(beam)` | the beam is broken, then clear |
| `pressed(switch)` | the switch is pressed, then let go |
| `moved(position, at_least=0.5)` | it moved far enough, either way |
| `through_range(angle, 0, 90)` | it has been to both ends of its range, in either order |
| `within(speed, 3000, tolerance=50)` | it stays close to a target for `for_s`, 0.5 s unless you say otherwise |
| `seen(condition)` | a function of yours is true |
| `can_devices(devices, buses=[...])` | every device answers, and the buses have no new errors meanwhile |
| `can_wiring(CAN_S0, CAN_S1)` | nothing went wrong on the buses while someone moved the wires |
| `steady_wiring(closed)` | a signal that should stay on did, while someone moved its wires |

`beam_break` and `pressed` still fail when the sensor is on from the start, as a broken sensor or wire can look like that.
They no longer look for flickering, or wait half a second after the sensor goes off.

## What they're made of

| Kind | Its job | Parts |
| --- | --- | --- |
| **Signal** | what to read | any function of yours |
| **Filter** | cleans up a signal | `on_for`, `debounced` |
| **Check** | decides when it worked | `beam_break`, `pressed`, `moved`, `through_range`, `within`, `seen`, `all_answer` |
| **Guard** | says what must not happen meanwhile | `no_flicker`, `no_dropouts`, `no_can_errors`, `no_increase` |

Two parts join them:

- **`guarded(check, guard, ...)`** passes when the check does. It fails at once if a guard sees something wrong first.
- **`until_done(guard, ...)`** has no check. It goes on until the operator answers the step's question, with no time limit. What a guard saw is shown
  right away, and it keeps counting, so the operator can go back and find the spot. It fails at the end if any guard saw something, even if all is well again.
  Its step needs an `ask`: without one it's a mistake in the list, reported when the list is added.

The one-line tests for wiring and CAN are short for these:

| One line | The same, from parts |
| --- | --- |
| `can_wiring(CAN_S0, CAN_S1)` | `until_done(no_can_errors(CAN_S0, CAN_S1))` |
| `can_wiring(CAN_S0, devices=devices)` | `until_done(no_can_errors(CAN_S0), no_dropouts(devices))` |
| `can_devices(devices, buses=[CAN_S0])` | `guarded(all_answer(devices, for_s=1), no_can_errors(CAN_S0))` |
| `steady_wiring(closed)` | `until_done(no_dropouts({"Signal": closed}))` |

### Filters

A filter takes a signal and gives one back, so it goes anywhere a signal does.

| Filter | What it does |
| --- | --- |
| `on_for(signal, 0.2)` | on only after 0.2 s of on without a break; off at once |
| `debounced(signal, 0.05)` | changes only once the signal has kept its new value for 0.05 s, both ways |

### Guards

| Guard | Fails on |
| --- | --- |
| `no_flicker(signal, changes=6, within_s=1)` | that many changes in that time. Both numbers are yours to give |
| `no_dropouts({"Feeder": connected, ...})` | a signal that goes off: how often, and for how long at most |
| `no_can_errors(CAN_S0, ...)` | new packet errors (sent or received), or the bus shutting itself off, on any of SystemCore's own buses |
| `no_increase("CANivore errors", count)` | a count of yours that goes up |

Guards compare with the moment the step opened, so old errors don't count. A count that goes down and up again counts from the lower number.

## Cookbook

**Break beam.** Little can go wrong, so the plain test does:

```python
beam_break(beam)
```

**Contact switch.** Its contacts bounce. Ask for a real press, and decide for yourself whether bouncing is a fault:

```python
pressed(on_for(switch, 0.2))
guarded(pressed(on_for(switch, 0.2)), no_flicker(switch, changes=10, within_s=0.5))
```

The guard reads the switch itself, as the filter would hide the flickering.

**Magnetic limit.** A hand can't press it. The same test works, and the step says to move the mechanism:

```python
pit.watch("top", "Push the elevator to the top, then let it down", pressed(top_limit), ask="Was it at the top?")
```

**An arm's range of motion.** Move it by hand from one end to the other. The step shows the lowest and highest position so far, so a stuck arm or an
encoder that counts the wrong way shows:

```python
pit.watch("arm", "Move the arm all the way up, then down", through_range(arm.angle, 5, 85, unit="°"))
```

The position is any function: a quadrature encoder on the robot's inputs, or the one in a motor controller. Give ends a little inside the real ones.
An encoder that counts from where it was switched on has to be zeroed first. If it isn't, `moved(position, at_least=80)` looks only at how far it went.

**CAN wiring.** Someone moves the wires, one section at a time. Packet errors come from the bus itself. Disconnects and time-outs belong to a device,
so list the devices to see those too, by name, which shows where to look:

```python
devices = {"Left shooter (11)": left.is_connected, "Feeder (14)": feeder.is_connected}

pit.watch("wires", "Move the CAN wires, one section at a time", can_wiring(CAN_S0, CAN_S1, devices=devices), ask="Moved them all?")
```

**CAN devices.** Nobody touches anything, and the robot goes on by itself. It needs a limit, as a missing device never answers:

```python
pit.watch("devices", "Looking for the CAN devices", can_devices(devices, buses=[CAN_S0, CAN_S1]), limit_s=5)
```

Every device has to answer for 1 second without a break (`for_s`). Passing on the first answer would hardly look at the bus.

**A normally closed switch's wires.** Nobody has to hold it: it reads on until it's pressed, so any change is the wire.

```python
pit.watch("limit-wires", "Move the limit switch's wires", steady_wiring(limit_closed), ask="Moved them all?")
```

**A normally open switch's wires.** There's no good test for these: a broken wire reads the same as a switch nobody presses. Test it with `pressed`, or
wire it normally closed.

**A bus that isn't SystemCore's,** such as a CANivore. Give a function that reads its error count from the vendor's library:

```python
until_done(no_can_errors(CAN_S0), no_increase("CANivore errors", canivore_errors))
```

## What these can't see

- **Very short dropouts.** The robot looks once per loop, about every 20 ms. A wire that's loose for less can be missed, but a bus's error counts may still show it.
- **A device's old answer.** Some vendor functions give the last value they received, even with the device unplugged. Use one that says whether the device is
  answering *now*, with a short time-out: a loose wire only shows once the device's data is late.
- **Which wire it is.** An error count belongs to the whole bus.
- *To try first:* how SystemCore's error counts behave with a loose wire. Until someone has pulled one on a real SystemCore, the CAN parts are marked as untested.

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

guarded(within(shooter.speed, 3000, tolerance=50), enough_battery(10))
```

## In all three languages

Names follow each language, as everywhere in [the API](api.md).

```python
pit.watch("switch", "Press the switch", guarded(pressed(on_for(switch, 0.2)), no_flicker(switch, changes=10, within_s=0.5)))
pit.watch("wires", "Move the CAN wires", can_wiring(CAN_S0, CAN_S1, devices={"Feeder (14)": feeder.is_connected}), ask="Moved them all?")
pit.watch("devices", "Looking for devices", can_devices({"Feeder (14)": feeder.is_connected}, buses=[CAN_S0]), limit_s=5)
```

```java
pit.watch("switch", "Press the switch", guarded(pressed(onFor(limit::get, 0.2)), noFlicker(limit::get, 10, 0.5)));
pit.watch("wires", "Move the CAN wires", canWiring(CAN_S0, CAN_S1).device("Feeder (14)", feeder::isConnected)).ask("Moved them all?");
pit.watch("devices", "Looking for devices", canDevices(CAN_S0).device("Feeder (14)", feeder::isConnected)).limit(5);
```

```cpp
pit.Watch("switch", "Press the switch", Guarded(Pressed(OnFor(pressed, 200_ms)), {NoFlicker(pressed, 10, 500_ms)}));
pit.Watch("wires", "Move the CAN wires", CanWiring({CAN_S0, CAN_S1}, {{"Feeder (14)", feederConnected}}), {.ask = "Moved them all?"});
pit.Watch("devices", "Looking for devices", CanDevices({{"Feeder (14)", feederConnected}}, {CAN_S0}), {.limit = 5_s});
```

## To settle in review

1. **The names,** above all `guarded`, `until_done` and `steady_wiring`.

Settled, 2027-01-01:

- **CAN errors** are packet errors, disconnects and time-outs. The first come from the bus, the others from the devices listed. A bus that's only busy isn't an error.
- **A wiring test keeps counting** after the first error, and shows it as it happens. It still fails at the end, and needs another try.
- **One-line tests** are for beams, limits, CAN and positions. `through_range` was added for the last.

What other teams do, and where this comes from: 6328 and others
[alert on CAN errors](https://github.com/Mechanical-Advantage/RobotCode2025Public/blob/main/src/main/java/org/littletonrobotics/frc2025/Robot.java) during a match; CTRE says to
[shake the wiring in sections](https://v6.docs.ctr-electronics.com/en/2025/docs/troubleshooting/canbus-troubleshooting.html) and watch the devices' lights; and WPILib explains
[how a broken wire reads](https://docs.wpilib.org/en/2024/docs/hardware/sensors/proximity-switches.html) on each kind of switch.
