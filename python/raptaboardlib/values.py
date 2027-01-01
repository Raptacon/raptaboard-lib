"""
Values of the robot's functions on the dashboard (:meth:`Raptaboard.publish <raptaboardlib.raptaboard.Raptaboard.publish>`).

They go through WPILib's own telemetry, so they're also in the robot's log file when that is on.
"""

from collections.abc import Callable
from dataclasses import dataclass
from typing import Any

import telemetry

from raptaboardlib.catalog import PageError
from raptaboardlib.failures import Failures, strict

ROOT = "/Telemetry"
"""Where WPILib's telemetry puts everything."""


@dataclass
class _Value:
    """One function, and how its value is sent."""

    function: Callable[[], Any]
    unit: str
    each: type | None = None
    """What its list is of, known from the first one with something in it."""


def _send(name: str, value: Any, about: _Value) -> None:
    if isinstance(value, (bool, str)):
        telemetry.log(name, value)
    elif isinstance(value, (int, float)):
        # A topic keeps its first type. Starting with a whole 0, it would drop every decimal after it.
        if about.unit:
            telemetry.log_unit(name, float(value), about.unit)
        else:
            telemetry.log(name, float(value))
    elif value is None:
        raise TypeError("it returned nothing (None). Does it have a return?")
    elif isinstance(value, (list, tuple)):
        if value:
            about.each = float if type(value[0]) is int else type(value[0])
        if about.each is not None:
            items = [float(each) for each in value] if about.each is float else list(value)
            telemetry.log(name, items, element_type=about.each)
    else:
        telemetry.log(name, value)


class Values:
    """Every function to call, and where its value goes.

    Args:
        failures: Told when one fails on a robot.
    """

    def __init__(self, failures: Failures) -> None:
        self._failures = failures
        self._all: dict[str, _Value] = {}

    def add(self, name: str, function: Callable[[], Any], unit: str) -> str:
        """Take one in. Returns its topic."""
        plain = name.strip("/")
        if not plain or plain.split("/")[0] == ROOT.strip("/"):
            raise PageError(f"publish: {name!r} has to be a name such as 'Shooter/speed'. It goes under {ROOT}.")
        if not callable(function):
            raise PageError(
                f"publish: {name!r} needs a function, to call later, not its value ({function!r}). "
                "Leave out the brackets after its name."
            )
        if plain in self._all:
            raise PageError(f"publish: there is already a value named {name!r}.")
        self._all[plain] = _Value(function, unit)
        return f"{ROOT}/{plain}"

    def update(self) -> None:
        """Call every function, and send what it returns."""
        for name, about in self._all.items():
            try:
                _send(name, about.function(), about)
                self._failures.clear(f"value {name}")
            except Exception as error:
                if strict():
                    error.add_note(f"This was the function given to publish({name!r}, ...).")
                    raise
                # Tried again every loop, as a sensor can come back.
                self._failures.tell(f"value {name}", f'Value "{name}" fails: {type(error).__name__}: {error}')
