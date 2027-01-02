# Shared tests

What the library has to do, in any language. Each language has one small runner that plays these files in WPILib's simulation, with simulated time.
Python's is [`python/tests/test_conformance.py`](../python/tests/test_conformance.py), and Java's is
[`ConformanceTest.java`](../wpilib/src/test/java/io/github/raptacon/raptaboard/ConformanceTest.java).

- [`motors.json`](motors.json): when a checklist step or a page's button may run motors, and when they stop.
- [`checks.json`](checks.json): how the ready-made checks decide a step.
- [`output.json`](output.json): what a sample with every widget, key and step has to send, in any language. Python's
  [`test_same_output.py`](../python/tests/test_same_output.py) writes it, and says how.

A change in behavior starts here, and every language then has to pass.

## A case

```json
{"name": "Disabling stops it",
 "step": {"command": true, "check": {"within": [2000, 50]}},
 "page": {},
 "timeline": [
   {"at": 0, "enabled": true, "expect": {"phase": "ready", "motor": "off"}},
   {"at": 0.5, "button": true, "expect": {"phase": "running", "motor": "on"}},
   {"at": 1, "enabled": false, "expect": {"phase": "blocked", "motor": "off"}}
 ]}
```

A case with both a `step` and a `page` runs twice: once on a checklist step, once on a page's button.

**What `expect` says has to be true from 0.1 s after the entry until the next one,** on every loop, not only once. So a motor that twitches fails. The last entry
goes on for 0.5 s. Inputs keep their value until an entry changes them.

One loop is 20 ms: the command scheduler, then `update()`.

### The step or page

| | |
| --- | --- |
| `command` | the step runs a motor command, so it's a `run` step; otherwise it's a `watch` step. A page always has one |
| `check` | the check and its arguments, in order: `within` (target, tolerance), `moved` (at least), `seen`, `triggered`, `triggered_for` (seconds), `triggered_and_released`, `beam_break`, `pressed`, `through_range` (low, high), `sensor_wiring`, `can_wiring`, `watch_until_done` (its `guards`). It reads `sensor`, or `can` |
| `filter` | the sensor goes through `debounced` (seconds) before the check |
| `cleared` | the check begins once the sensor reads this, with `start_from_cleared` |
| `guards` | what must not happen during the check: `no_flicker` (changes, seconds), `no_increase`, both from `sensor` itself, or `no_can_errors`. In alphabetical order, as not every language keeps the order |
| `sticky` | for `triggered_and_released`, `beam_break` and `pressed` |
| `limit` | seconds. 5 if left out, except that a `watch` step then has none |
| `ask` | the step has a question for the operator |
| `toggle` | one press turns the motor on and the next off |
| `idle` | it has an idle command |

The unit is always `rpm` for `within` and `turns` for `moved` and `through_range`. The button is A (`FACE_DOWN`) on controller 0.

### Inputs

| | At first | |
| --- | --- | --- |
| `mode` | `"utility"` | or `"teleop"`, `"auto"` |
| `enabled`, `fms` | `false` | |
| `button` | `false` | A is down |
| `plugged_in` | `true` | the controller |
| `sensor` | `0` | a number, or true and false |
| `can` | `[0, 0, 0]` | the counts of `CAN_S0`: receive errors, transmit errors, bus-off |
| `open` | `true` | raptaboard shows the page, or has the step open. Opening a step again is a new try |
| `dashboard` | `true` | false: raptaboard has gone, with its topics |
| `answered` | `false` | the operator said yes |
| `own_button` | `false` | the robot's own button for the same subsystem is down, which wants to run its command |
| `taken` | `false` | a command that refuses to be interrupted has the subsystem |
| `cancel_all` | | true cancels every command, once |
| `updates` | `true` | the robot calls `update()` |

### What to expect

| | |
| --- | --- |
| `motor` | `"on"`: the step's or page's command runs. `"idle"`: its idle command. `"off"`: nothing. `"default"`, `"own_button"`, `"taken"`: the robot's own command of that name |
| `phase`, `message`, `passed`, `measured`, `reason` | what the robot tells raptaboard. Left out of its message, they're `null` |
