"""
Checks: how the robot decides that a ``watch`` step worked, and the parts to build your own from.

Most steps need one of these. Give it to :meth:`Checklist.watch`. Each takes a
function that reads the sensor, not its value now, so it can look again
every loop:

- :func:`moved`: turned or pushed far enough by hand.
- :func:`triggered`: a sensor changed: a switch, a beam, a magnet.
- :func:`triggered_for`: it changed, and stayed that way for a while.
- :func:`triggered_and_released`: it changed, and then changed back.
- :func:`beam_break` and :func:`pressed`: the same, with the words for a beam and for a switch.
- :func:`through_range`: moved by hand from one end of its range to the other.
- :func:`within`: a reading stayed close to a target.
- :func:`can_wiring`: no errors on the CAN buses while someone moves the wires.
- :func:`sensor_wiring`: a sensor didn't change while someone moves its wires.
- :func:`seen`: anything else, as a function that is true or false.

Example:
    >>> from raptaboardlib import Checklist, beam_break, moved
    >>> feeder = Checklist("feeder", "Feeder")
    >>> feeder.watch("turn", "Turn the roller by hand", moved(lambda: 0.0, at_least=0.5, unit="turns"))
    >>> feeder.watch("beam", "Block the beam", beam_break(lambda: False), ask="Does it show broken?")

When one of those isn't enough, build on it. Nothing here is judged unless you ask:

- :func:`debounced` is a filter: it cleans up a signal.
- :func:`start_from_cleared` has the operator clear the sensor before a check begins.
- **Guards** say what must not happen meanwhile: :func:`no_flicker`, :func:`no_change`, :func:`no_dropouts`,
  :func:`no_can_errors`, :func:`no_increase`.
- :func:`check_while` is a check that also fails if a guard sees something. :func:`watch_until_done` is only guards, until the
  operator says they're done.

    >>> from raptaboardlib import check_while, debounced, no_flicker, pressed
    >>> switch = lambda: False
    >>> check = check_while(pressed(debounced(switch, 0.05)), no_flicker(switch, changes=10, within_s=0.5))

Each check but :func:`seen` also brings a widget to its step, showing what the
robot reads now: a light for a beam or a switch, a number for the others (for
:func:`moved`, how far it has moved since the step began). A test of wiring has none of its own, or its sensor's light. Once one of these
passes, the step waits for the operator to tap Next, so they see that it did;
:func:`seen` goes on by itself. ``acknowledge`` changes that for one step.

Writing your own (most teams never need to): a check is a function that takes
a :class:`Look` and yields, once a loop, what the operator should do now. It
gets the next :class:`Look` back, and returns a :class:`Found` when it knows.
:func:`seen` is the shortest example.
"""

from collections import deque
from collections.abc import Callable, Generator
from dataclasses import dataclass, replace
from math import inf

from wpilib import CANPort, RobotController
from wpimath import Debouncer


@dataclass(frozen=True)
class Look:
    """What a check is told each loop.

    Attributes:
        now: The time, seconds.
        answered: The operator has said yes to the step's question.
        last: The step's time is up: return a :class:`Found` now, or the step fails.
    """

    now: float
    answered: bool = False
    last: bool = False


@dataclass(frozen=True)
class Ask:
    """Yield this instead of text to have the operator asked now, before the check is finished.

    Keep yielding it until :attr:`Look.answered`. A check that never does is
    followed by the question. With no question on the step it counts as answered.

    Attributes:
        message: Shown with the question, such as what the robot saw.
    """

    message: str = ""


@dataclass(frozen=True)
class Found:
    """What a check found.

    Attributes:
        passed: Whether it worked.
        measured: What was measured, for the log, such as ``"moved 0.62 turns"``.
        reason: Why it failed.
    """

    passed: bool
    measured: str = ""
    reason: str = ""


@dataclass(frozen=True)
class Reading:
    """What a check reads, for the dashboard to show on its step.

    Attributes:
        read: Reads it: a number, or true and false.
        title: The widget's title.
        on: What true is called, such as ``"broken"``. Left out, it's a number.
        off: What false is called.
        unit: A number's units.
    """

    read: Callable[[], bool | float]
    title: str
    on: str = ""
    off: str = ""
    unit: str = ""

    def amount(self) -> str:
        """What a number reads now, as text with its unit. Empty for true and false."""
        return "" if self.on else _amount(self.read(), self.unit)


Watching = Generator[str | Ask, Look, Found]
"""A check that has started."""

Check = Callable[[Look], Watching]
"""A check that can be started, once for each try."""


@dataclass(frozen=True)
class CheckWithReading:
    """A check that also says what it reads. It's used like any other.

    Attributes:
        check: The check itself.
        reading: What it reads. None shows nothing.
        needs_ask: It goes on until the operator answers, so its step has to have a question.
    """

    check: Check
    reading: Reading | None = None
    needs_ask: bool = False

    def __call__(self, look: Look) -> Watching:
        return self.check(look)


def _amount(value: float, unit: str) -> str:
    text = f"{value:.4g}"
    # "1.0 turns" reads right, "1 turns" doesn't.
    return f"{'1.0' if text == '1' and unit else text} {unit}".rstrip()


def moved(position: Callable[[], float], *, at_least: float, unit: str = "") -> Check:
    """Passes once a position has changed enough, either way, since the step began.

    Args:
        position: Reads the position, such as ``lambda: encoder.get()``.
        at_least: How far it must move, in the position's own units.
        unit: The units' name, for the message and the log.

    Example:
        >>> check = moved(lambda: 1.0, at_least=0.5, unit="turns")
    """

    start: float | None = None

    def so_far() -> float:
        # From where the step began, so it shows how much is left to go.
        return 0.0 if start is None else abs(position() - start)

    def watch(look: Look) -> Watching:
        nonlocal start
        start = position()
        # Written so that a reading that isn't a number (nan) never passes.
        while not (distance := abs(position() - start)) >= at_least:
            if look.last:
                return Found(False, f"moved {_amount(distance, unit)}", f"It has to move {_amount(at_least, unit)}")
            look = yield f"Move it at least {_amount(at_least, unit)}"
        return Found(True, f"moved {_amount(distance, unit)}")

    return CheckWithReading(watch, Reading(so_far, "Moved", unit=unit))


def through_range(position: Callable[[], float], low: float, high: float, *, unit: str = "") -> Check:
    """Passes once a position has been to both ends of its range, in either order.

    For an arm or elevator moved by hand. The step says how far it got so far,
    so one that sticks shows, and so does a sensor that counts the wrong way.
    An encoder that counts from where it was switched on has to be zeroed
    first; :func:`moved` doesn't need that.

    Args:
        position: Reads the position, from any encoder.
        low: The low end. A little inside the real one.
        high: The high end.
        unit: The units' name, for the message and the log.

    Raises:
        ValueError: If low isn't below high.

    Example:
        >>> check = through_range(lambda: 0.0, 5, 85, unit="deg")
    """
    if not low < high:
        raise ValueError(f"through_range goes from low to high, not from {low:g} to {high:g}.")

    def watch(look: Look) -> Watching:
        lowest, highest = inf, -inf
        while True:
            # A reading that isn't a number (nan) is neither.
            reading = position()
            if reading < lowest:
                lowest = reading
            if reading > highest:
                highest = reading
            seen = "no reading" if lowest > highest else f"{_amount(lowest, unit)} to {_amount(highest, unit)}"
            left = [_amount(low, unit)] if lowest > low else []
            left += [_amount(high, unit)] if highest < high else []
            if not left:
                return Found(True, seen)
            if look.last:
                return Found(False, seen, f"It has to reach {' and '.join(left)}")
            look = yield f"Move it to {' and '.join(left)}. So far: {seen}"

    return CheckWithReading(watch, Reading(position, "Now", unit=unit))


def within(value: Callable[[], float], target: float, *, tolerance: float, for_s: float = 0.5, unit: str = "") -> Check:
    """Passes once a reading has stayed close to a target for a while.

    Args:
        value: Reads the value.
        target: What it should be.
        tolerance: How far off it may be, either way.
        for_s: How long it has to stay there, seconds.
        unit: The units' name, for the message and the log.

    Example:
        >>> check = within(lambda: 12.6, 12.5, tolerance=0.3, unit="V")
    """

    def watch(look: Look) -> Watching:
        since = None
        while True:
            reading = value()
            if not abs(reading - target) <= tolerance:
                since = None
            elif since is None:
                since = look.now
            if since is not None and look.now - since >= for_s:
                return Found(True, f"{_amount(reading, unit)} for {look.now - since:.1f} s")
            if look.last:
                return Found(False, _amount(reading, unit), f"It has to stay within {tolerance:g} of {target:g}")
            look = yield f"Waiting for {_amount(target, unit)}"

    return CheckWithReading(watch, Reading(value, "Now", unit=unit))


def seen(condition: Callable[[], bool], message: str = "", *, measured: Callable[[], str] = str) -> Check:
    """Passes the first time a function is true: for anything the other checks don't cover.

    Args:
        condition: What to wait for, such as ``lambda: encoder.is_connected()``.
        message: What the operator should do meanwhile. Left out, the step's title says it.
        measured: Makes the text for the log, once it's true.

    Example:
        >>> check = seen(lambda: True, "Plug the camera in")
    """

    def watch(look: Look) -> Watching:
        while not condition():
            yield message
        return Found(True, measured())

    return watch


class _Trigger:
    """A yes or no sensor that's triggered when it reads something else than when the step opened."""

    def __init__(self, signal: Callable[[], bool]) -> None:
        self._signal = signal
        self._at_first: bool | None = None

    def start(self) -> None:
        self._at_first = bool(self._signal())

    def __call__(self) -> bool:
        return self._at_first is not None and bool(self._signal()) != self._at_first


def triggered(
    signal: Callable[[], bool],
    *,
    title: str = "Sensor",
    on: str = "triggered",
    off: str = "released",
    trigger: str = "Trigger the sensor",
) -> Check:
    """Passes once a sensor is triggered: a switch, a beam, a Hall effect sensor, or any other that's true or false.

    It makes no difference which way round it reads, normally open or normally
    closed: what it reads when the step opens is released, and the other is
    triggered. So it has to be released when the step opens;
    :func:`start_from_cleared` sees to that.

    Args:
        signal: Reads the sensor.
        title: The title of its light.
        on: What the light says when it's triggered.
        off: What it says when it isn't.
        trigger: Tells the operator to trigger it.

    Example:
        >>> check = triggered(lambda: False, trigger="Move the elevator to the top")
    """
    return triggered_for(signal, 0, title=title, on=on, off=off, trigger=trigger)


def triggered_for(
    signal: Callable[[], bool],
    for_s: float,
    *,
    title: str = "Sensor",
    on: str = "triggered",
    off: str = "released",
    trigger: str = "Trigger the sensor",
    hold: str = "Keep it triggered",
) -> Check:
    """Passes once a sensor has been triggered for a while without a break. Like :func:`triggered`, it reads either way.

    Args:
        signal: Reads the sensor.
        for_s: How long, seconds.
        title: The title of its light.
        on: What the light says when it's triggered.
        off: What it says when it isn't.
        trigger: Tells the operator to trigger it.
        hold: To keep it that way.

    Example:
        >>> check = triggered_for(lambda: False, 0.2)
    """
    sensor = _Trigger(signal)

    def watch(look: Look) -> Watching:
        sensor.start()
        since, longest = None, 0.0
        while True:
            if not sensor():
                since = None
            elif since is None:
                since = look.now
            if since is not None:
                longest = max(longest, look.now - since)
                # Not exactly, as times are sums of loops.
                if longest >= for_s - 1e-6:
                    return Found(True, f"{on} for {_amount(longest, 's')}" if for_s else on)
            if look.last and (longest or since is not None):
                need = f"It has to stay {on} for {_amount(for_s, 's')}"
                return Found(False, f"{on} for {_amount(longest, 's')}", need)
            if look.last:
                return Found(False, f"stayed {off}", f"It never read {on}")
            look = yield trigger if since is None else hold

    return CheckWithReading(watch, Reading(sensor, title, on, off))


def triggered_and_released(
    signal: Callable[[], bool],
    *,
    sticky: bool = False,
    title: str = "Sensor",
    on: str = "triggered",
    off: str = "released",
    trigger: str = "Trigger the sensor",
    hold: str = "Keep it triggered",
    release: str = "Now release it",
) -> Check:
    """Passes once a sensor is triggered and then released again. Like :func:`triggered`, it reads either way round.

    The step's question is asked while it's still triggered, so one person
    keeps it there and the other answers. It doesn't judge how steady the
    signal is: add :func:`no_flicker` for that.

    Args:
        signal: Reads the sensor.
        sticky: For one person alone. The question comes after the sensor is
            released, with what was seen.
        title: The title of its light.
        on: What the light says when it's triggered.
        off: What it says when it isn't.
        trigger: Tells the operator to trigger it.
        hold: To keep it that way while they answer.
        release: To release it.

    Example:
        >>> check = triggered_and_released(lambda: False, trigger="Hold a magnet to it", release="Take it away")
    """
    sensor = _Trigger(signal)

    def watch(look: Look) -> Watching:
        sensor.start()
        while not sensor():
            if look.last:
                return Found(False, f"stayed {off}", f"It never read {on}")
            look = yield trigger
        began, is_on = look.now, True
        # Asked with it still on, unless it's sticky.
        while not sticky and not look.answered:
            look = yield Ask(hold) if is_on else trigger
            if (now_on := sensor()) and not is_on:
                began = look.now
            is_on = now_on
        while sensor():
            if look.last:
                return Found(False, f"stayed {on}", f"It never went back to {off}")
            look = yield release
        measured = f"{on} for {look.now - began:.1f} s, then {off}"
        while not look.answered:
            look = yield Ask(f"Seen: {measured}")
        return Found(True, measured)

    return CheckWithReading(watch, Reading(sensor, title, on, off))


def beam_break(signal: Callable[[], bool], *, sticky: bool = False) -> Check:
    """:func:`triggered_and_released` in the words of a beam break sensor: a hand comes and goes.

    Args:
        signal: Reads the sensor, either way round. The beam has to be clear when the step opens.
        sticky: For one person alone. The question comes after the beam is
            clear again, with what was seen.

    Example:
        >>> check = beam_break(lambda: False, sticky=True)
    """
    return triggered_and_released(
        signal,
        sticky=sticky,
        title="Beam",
        on="broken",
        off="clear",
        trigger="Block the beam",
        hold="Keep the beam blocked",
        release="Now take your hand out",
    )


def pressed(signal: Callable[[], bool], *, sticky: bool = False) -> Check:
    """:func:`triggered_and_released` in the words of a switch that's pressed by hand.

    Args:
        signal: Reads the switch, normally open or normally closed. Nobody may press it when the step opens.
        sticky: For one person alone. The question comes after the switch is
            let go, with what was seen.

    Example:
        >>> check = pressed(lambda: False)
    """
    return triggered_and_released(
        signal,
        sticky=sticky,
        title="Switch",
        on="pressed",
        off="released",
        trigger="Press the switch",
        hold="Keep the switch pressed",
        release="Now let go of the switch",
    )


Guard = Callable[[], Callable[[float], str]]
"""What must not happen while a check goes on.

It's called each time the step opens, and gives back a function that looks once
a loop: it takes the time in seconds, and returns what's wrong, or nothing.
"""


def debounced(signal: Callable[[], bool], for_s: float) -> Callable[[], bool]:
    """A signal that changes only once it has kept its new value for a while, both ways.

    Args:
        signal: Reads the sensor.
        for_s: How long, seconds.

    Example:
        >>> check = pressed(debounced(lambda: False, 0.05))
    """
    filter = Debouncer(for_s, Debouncer.DebounceType.BOTH)
    return lambda: filter.calculate(bool(signal()))


def no_flicker(signal: Callable[[], bool], *, changes: int, within_s: float) -> Guard:
    """Nothing may change this often, as a loose wire does. Give it the sensor itself, not a filtered one.

    Args:
        signal: Reads the sensor.
        changes: This many changes, on and off counted separately, is too many.
        within_s: In this time, seconds.

    Raises:
        ValueError: If changes is less than 2, or within_s isn't more than 0.

    Example:
        >>> guard = no_flicker(lambda: False, changes=6, within_s=1)
    """
    if changes < 2 or not within_s > 0:
        raise ValueError(f"no_flicker needs 2 or more changes in more than 0 s, not {changes} in {within_s:g} s.")

    def begin() -> Callable[[float], str]:
        was, times = bool(signal()), deque[float](maxlen=changes)

        def look(now: float) -> str:
            nonlocal was
            if (on := bool(signal())) != was:
                was = on
                times.append(now)
                # Not exactly, as times are sums of loops.
                if len(times) == changes and times[-1] - times[0] <= within_s + 1e-6:
                    return f"The signal flickers: {changes} changes in {within_s:g} s"
            return ""

        return look

    return begin


def _count_times(is_wrong: Callable[[], bool], text: str) -> Callable[[float], str]:
    """Counts how often something is wrong, and for how long at most."""
    count, longest, since = 0, 0.0, None

    def look(now: float) -> str:
        nonlocal count, longest, since
        if since is not None:
            longest = max(longest, now - since)
        if not is_wrong():
            since = None
        elif since is None:
            count, since = count + 1, now
        return f"{text} {count}\u00d7, longest {_amount(longest, 's')}" if count else ""

    return look


def no_change(signal: Callable[[], bool], name: str = "The signal") -> Guard:
    """A signal may not change from what it read when the step opened, whichever that is.

    It counts how often it does, and for how long.

    Args:
        signal: Reads it.
        name: What it's called in the message.

    Example:
        >>> guard = no_change(lambda: False, "The limit switch")
    """

    def begin() -> Callable[[float], str]:
        sensor = _Trigger(signal)
        sensor.start()
        return _count_times(sensor, f"{name} changed")

    return begin


def no_dropouts(signal: Callable[[], bool], name: str = "The signal") -> Guard:
    """A signal that should be true may not go false, such as whether a device answers.

    It counts how often it does, and for how long. Unlike :func:`no_change`,
    it's also wrong if it's false when the step opens.

    Args:
        signal: Reads it: true while all is well.
        name: What it's called in the message.

    Example:
        >>> guard = no_dropouts(lambda: True, "The feeder")
    """
    return lambda: _count_times(lambda: not signal(), f"{name} dropped out")


class _Rise:
    """How much a count went up in all. Going down doesn't take anything off."""

    def __init__(self, first: float) -> None:
        self._last = first
        self.total = 0.0

    def add(self, count: float) -> float:
        if count > self._last:
            self.total += count - self._last
        if count == count:  # Not nan.
            self._last = count
        return self.total


def no_increase(name: str, count: Callable[[], float]) -> Guard:
    """A count of yours may not go up, such as the errors of a CANivore. What it was when the step opened is fine.

    Args:
        name: What it counts, for the message.
        count: Reads it.

    Example:
        >>> guard = no_increase("CANivore errors", lambda: 0)
    """

    def begin() -> Callable[[float], str]:
        rise = _Rise(count())

        def look(now: float) -> str:
            return f"{name}: up {total:g}" if (total := rise.add(count())) else ""

        return look

    return begin


def _can_status(bus: CANPort) -> tuple[int, int, int]:
    """A bus's receive errors, transmit errors, and how often it shut itself off."""
    status = RobotController.get_can_status(bus)
    return status.receive_error_count, status.transmit_error_count, status.bus_off_count


def no_can_errors(*buses: CANPort) -> Guard:
    """No CAN bus may have a new error: one in receiving or sending, or shutting itself off.

    It goes by WPILib's counts for each bus, so it can't say which device or
    wire it was. Errors from before the step opened don't count.

    Args:
        buses: The buses, such as ``CANPort.CAN_S0``.

    Raises:
        ValueError: Without a bus.

    Example:
        >>> from wpilib import CANPort
        >>> guard = no_can_errors(CANPort.CAN_S0, CANPort.CAN_S1)
    """
    if not buses:
        raise ValueError("no_can_errors needs a bus, such as CANPort.CAN_S0.")

    def begin() -> Callable[[float], str]:
        rises = {bus: [_Rise(count) for count in _can_status(bus)] for bus in buses}

        def look(now: float) -> str:
            wrong = []
            for bus, counts in rises.items():
                receive, transmit, off = (rise.add(count) for rise, count in zip(counts, _can_status(bus), strict=True))
                parts = [f"error count up {receive + transmit:g}"] if receive + transmit else []
                parts += [f"shut itself off {off:g}\u00d7"] if off else []
                if parts:
                    wrong.append(f"{bus.name}: {', '.join(parts)}")
            return "; ".join(wrong)

        return look

    return begin


def check_while(check: Check, *guards: Guard) -> Check:
    """A check that also fails as soon as a guard sees something wrong.

    Args:
        check: Decides when it worked, and brings its widget.
        guards: What must not happen meanwhile.

    Raises:
        ValueError: Without a guard.

    Example:
        >>> beam = lambda: False
        >>> check = check_while(beam_break(beam), no_flicker(beam, changes=6, within_s=1))
    """
    if not guards:
        raise ValueError("check_while needs a guard, such as no_flicker(...).")

    def watch(look: Look) -> Watching:
        looks = [begin() for begin in guards]
        watching = check(look)
        said = None
        while True:
            if wrong := "; ".join(text for each in looks if (text := each(look.now))):
                return Found(False, "", wrong)
            try:
                said = next(watching) if said is None else watching.send(look)
            except StopIteration as done:
                return done.value
            look = yield said

    has = check if isinstance(check, CheckWithReading) else CheckWithReading(check)
    return CheckWithReading(watch, has.reading, has.needs_ask)


def start_from_cleared(check: Check, cleared: Callable[[], bool], message: str = "Clear the sensor first") -> Check:
    """Has the operator clear the sensor, or whatever else is in the way, before a check begins.

    :func:`triggered` and the like take what a sensor reads at first for
    released. This makes sure that it is.

    Args:
        check: Begins once it's cleared.
        cleared: Says whether it is: true when nothing triggers the sensor.
        message: Tells the operator what to do until then.

    Example:
        >>> beam = lambda: False  # True while it's blocked.
        >>> check = start_from_cleared(beam_break(beam), lambda: not beam(), "Take everything out of the feeder")
    """
    has = check if isinstance(check, CheckWithReading) else CheckWithReading(check)
    waiting = True

    def watch(look: Look) -> Watching:
        nonlocal waiting
        waiting = True
        while not cleared():
            if look.last:
                return Found(False, "", "It was never cleared")
            look = yield message
        waiting = False
        return (yield from check(look))

    reading = has.reading
    if reading is not None and reading.on:
        # Until it begins, the check can't know what triggered is.
        read = reading.read
        reading = replace(reading, read=lambda: not cleared() if waiting else read())
    return CheckWithReading(watch, reading, has.needs_ask)


def watch_until_done(*guards: Guard) -> Check:
    """Only watches for trouble, until the operator answers the step's question.

    What a guard sees is shown at once, and it goes on counting, so the
    operator can go back and find the spot. Any of it fails the step in the
    end, even if all is well again. The step needs an ``ask``.

    Args:
        guards: What must not happen.

    Raises:
        ValueError: Without a guard.

    Example:
        >>> check = watch_until_done(no_dropouts(lambda: True, "The feeder"))
    """
    if not guards:
        raise ValueError("watch_until_done needs a guard, such as no_dropouts(...).")

    def watch(look: Look) -> Watching:
        looks = [begin() for begin in guards]
        wrong = [""] * len(looks)
        began = look.now
        while True:
            # What one saw stays, even if it has nothing to say now.
            wrong = [each(look.now) or before for each, before in zip(looks, wrong, strict=True)]
            all_wrong = "; ".join(text for text in wrong if text)
            if look.answered:
                return Found(not all_wrong, "" if all_wrong else f"no problems in {look.now - began:.1f} s", all_wrong)
            look = yield Ask(all_wrong or "No problems so far")

    return CheckWithReading(watch, needs_ask=True)


def can_wiring(*buses: CANPort) -> Check:
    """Fails on any new error on the CAN buses while someone moves the wires. They say when they're done.

    The same as ``watch_until_done(no_can_errors(...))``. The step needs an ``ask``.

    Args:
        buses: The buses, such as ``CANPort.CAN_S0``.

    Raises:
        ValueError: Without a bus.

    Example:
        >>> from raptaboardlib import Checklist
        >>> from wpilib import CANPort
        >>> pit = Checklist("pit", "Pit")
        >>> check = can_wiring(CANPort.CAN_S0, CANPort.CAN_S1)
        >>> pit.watch("wires", "Move the CAN wires, one section at a time", check, ask="Moved them all?")
    """
    return watch_until_done(no_can_errors(*buses))


def sensor_wiring(signal: Callable[[], bool]) -> Check:
    """Fails if a sensor changes while someone moves its wires, and nobody triggers it. They say when they're done.

    It works on a switch that's closed meanwhile, as a broken wire opens it. An
    open one reads the same with a broken wire. The same as
    ``watch_until_done(no_change(...))``, with a light. The step needs an ``ask``.

    Args:
        signal: Reads the sensor, either way round.

    Example:
        >>> check = sensor_wiring(lambda: True)
    """
    sensor = _Trigger(signal)
    until_done = watch_until_done(no_change(signal, "The sensor"))

    def watch(look: Look) -> Watching:
        sensor.start()
        return until_done(look)

    return CheckWithReading(watch, Reading(sensor, "Sensor", "changed", "steady"), needs_ask=True)
