"""
What happens when a page, a checklist or a robot's function has a mistake.

**In tests and the simulator** a mistake is an ordinary error that stops the program, so
``python -m robotpy test`` finds it. **On a robot** the code goes on without the page, list or value that
has it: a dashboard's typo must not stop a robot at an event. It's never silent: an alert and a Driver
Station message say what was left out, and which line of the robot's code to fix.

You don't need this file to use the library.

On a robot, a call such as ``gauge(speed, 0, 1, max_valeu=1)`` gives a :class:`Broken` widget, which remembers its mistake.
So does the page it goes on, and :meth:`Raptaboard.add <raptaboardlib.raptaboard.Raptaboard.add>` leaves that page out.
"""

import functools
import os
import sys
from collections.abc import Callable, Iterable, Iterator
from dataclasses import dataclass, field
from pathlib import Path
from typing import Any, Concatenate, ParamSpec, TypeVar

import wpilib
from wpiutil import Alert

P = ParamSpec("P")
T = TypeVar("T")
S = TypeVar("S")

_HERE = f"{Path(__file__).parent}{os.sep}"


def strict() -> bool:
    """Whether a mistake stops the program: everywhere but on a real robot."""
    return not wpilib.RobotBase.is_real()


def _line() -> str:
    """The robot code's line that is running now, such as ``robot.py:42``."""
    frame = sys._getframe(1)
    # A dataclass's own __init__ is in the "file" <string>.
    while frame is not None and frame.f_code.co_filename.startswith((_HERE, "<")):
        frame = frame.f_back
    return "" if frame is None else f"{Path(frame.f_code.co_filename).name}:{frame.f_lineno}"


@dataclass(frozen=True)
class Mistake:
    """A mistake that was met on a robot.

    Attributes:
        error: The error it would be anywhere else.
        line: The robot code's line.
    """

    error: Exception
    line: str = field(default_factory=_line)


class Broken:
    """Stands in for something that couldn't be made on a robot, such as a widget. What it goes in is left out.

    Robot code that uses it meanwhile does no harm: anything asked of it gives the same again, and it's false.

    Args:
        mistake: Why.
    """

    def __init__(self, mistake: Mistake) -> None:
        self.mistake = mistake

    def __getattr__(self, name: str) -> "Broken":
        if name.startswith("__"):
            raise AttributeError(name)
        return self

    def __call__(self, *args: Any, **kwargs: Any) -> "Broken":
        return self

    def __iter__(self) -> "Iterator[Broken]":
        yield self

    def __bool__(self) -> bool:
        return False


def first_mistake(things: Iterable[Any]) -> Mistake | None:
    """The first mistake that one of `things` remembers, also in a list or dict of them."""
    for thing in things:
        if isinstance(thing, (list, tuple)):
            found = first_mistake(thing)
        elif isinstance(thing, dict):
            found = first_mistake(thing.values())
        else:
            found = getattr(thing, "mistake", None)
        if isinstance(found, Mistake):
            return found
    return None


def or_broken(make: Callable[P, T]) -> Callable[P, T]:
    """For a function that makes something: on a robot, a mistake gives a :class:`Broken` instead of an error."""

    @functools.wraps(make)
    def call(*args: P.args, **kwargs: P.kwargs) -> T:
        if (mistake := first_mistake([args, kwargs])) is not None:
            return Broken(mistake)  # type: ignore[return-value]
        try:
            return make(*args, **kwargs)
        except Exception as error:
            if strict():
                raise
            return Broken(Mistake(error))  # type: ignore[return-value]

    return call


def remembered(method: Callable[Concatenate[S, P], None]) -> Callable[Concatenate[S, P], None]:
    """For a method that adds to a page or list: on a robot, a mistake goes in its ``mistake`` instead of an error.

    After the first one nothing more is added, as it's left out anyway.
    """

    @functools.wraps(method)
    def call(self: S, *args: P.args, **kwargs: P.kwargs) -> None:
        if getattr(self, "mistake", None) is not None:
            return
        mistake = first_mistake([args, kwargs])
        if mistake is None:
            try:
                method(self, *args, **kwargs)
                return
            except Exception as error:
                if strict():
                    raise
                mistake = Mistake(error)
        self.mistake = mistake  # type: ignore[attr-defined]

    return call


class Reports:
    """What was left out, as alerts for the dashboard and messages for the Driver Station."""

    def __init__(self) -> None:
        self._alerts: dict[str, tuple[str, Alert]] = {}

    def tell(self, about: str, text: str, line: str = "") -> None:
        """Say what was left out, once.

        Args:
            about: What it's about, such as ``page flywheel``. Something new about it replaces what was said.
            text: The message.
            line: The robot code's line, for the Driver Station and its log.
        """
        if about in self._alerts and self._alerts[about][0] == text:
            return
        self.clear(about)
        alert = Alert(text, Alert.Level.MEDIUM)
        alert.set(True)
        self._alerts[about] = (text, alert)
        wpilib.report_error(f"raptaboard: {text}" + (f" ({line})" if line else ""), False)

    def clear(self, about: str) -> None:
        """It works now."""
        _, alert = self._alerts.pop(about, ("", None))
        if alert is not None:
            alert.close()
