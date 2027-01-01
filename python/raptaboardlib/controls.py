"""
The controller button a person holds to let a checklist step, or a page, run motors.

The button goes the way driving does, from the Driver Station to the robot, so
a dashboard that freezes can't keep a motor running. Any controller works; it
doesn't need to be one the robot code already uses.

Example:
    >>> from wpilib import Gamepad
    >>> from raptaboardlib import controller_button
    >>> spin = controller_button(0, Gamepad.Button.FACE_DOWN)
    >>> spin.name
    'A on controller 0'
"""

import math
from collections.abc import Callable
from dataclasses import dataclass
from typing import Any

import wpilib

from raptaboardlib.mistakes import or_broken

BUTTONS = {
    "face_down": "A",
    "face_right": "B",
    "face_left": "X",
    "face_up": "Y",
    "left_bumper": "Left bumper",
    "right_bumper": "Right bumper",
    "back": "Back",
    "start": "Start",
    "left_stick": "Left stick",
    "right_stick": "Right stick",
    "dpad_up": "D-pad up",
    "dpad_down": "D-pad down",
    "dpad_left": "D-pad left",
    "dpad_right": "D-pad right",
}
"""Each button by its place, as WPILib's ``Gamepad`` names it, and what an Xbox controller calls it."""

STICKS = {
    "left_stick_move": "Left stick",
    "right_stick_move": "Right stick",
    "left_trigger": "Left trigger",
    "right_trigger": "Right trigger",
}
"""What else a hint can point at (:meth:`Page.hint`). ``left_stick`` alone is pressing the stick in."""

_AXES = {
    wpilib.Gamepad.Axis.LEFT_X: "left_stick_move",
    wpilib.Gamepad.Axis.LEFT_Y: "left_stick_move",
    wpilib.Gamepad.Axis.RIGHT_X: "right_stick_move",
    wpilib.Gamepad.Axis.RIGHT_Y: "right_stick_move",
    wpilib.Gamepad.Axis.LEFT_TRIGGER: "left_trigger",
    wpilib.Gamepad.Axis.RIGHT_TRIGGER: "right_trigger",
}

PORTS = range(6)
"""The controllers' numbers in the Driver Station."""


def on_controller(port: int | None, name: str) -> str:
    """How people are told which controller: by its name if it has one, else its number.

    Example:
        >>> on_controller(1, ""), on_controller(1, "mechanisms")
        ('controller 1', 'the mechanisms controller')
    """
    return f"the {name} controller" if name else f"controller {port}"


def port_of(controller: Any) -> int:
    """A controller's number in the Driver Station.

    Args:
        controller: The number, or any of WPILib's controllers, such as a ``Gamepad`` or ``CommandXboxController``.

    Raises:
        ValueError: If there can't be a controller with this number, or it's something else.
    """
    found = controller
    # A command controller has a CommandGenericHID, and that has the GenericHID that knows its port.
    for _ in range(3):
        if hasattr(found, "get_port") or not hasattr(found, "get_hid"):
            break
        found = found.get_hid()
    port = found.get_port() if hasattr(found, "get_port") else found
    if not isinstance(port, int) or isinstance(port, bool):
        raise ValueError(f"The controller is its number, or one of WPILib's controllers, not {controller!r}.")
    if port not in PORTS:
        raise ValueError(f"Controllers are numbered 0 to {PORTS[-1]}, not {port}.")
    return port


def place_of(button: Any, *, axes: bool = False) -> str:
    """raptaboard's name for a button's place, such as ``face_down``.

    Args:
        button: One of WPILib's ``Gamepad.Button``.
        axes: Take a ``Gamepad.Axis`` too.

    Raises:
        ValueError: If it's something else, or raptaboard can't show it.
    """
    if axes and isinstance(button, wpilib.Gamepad.Axis):
        return _AXES[button]
    if isinstance(button, wpilib.Gamepad.Button):
        place = button.name.lower()
        if place in BUTTONS:
            return place
        raise ValueError(f"raptaboard can't show the button {button.name}, only {', '.join(BUTTONS).upper()}.")
    if isinstance(button, str) and button.lower() in BUTTONS:
        raise ValueError(f"The button is Gamepad.Button.{button.upper()}, from wpilib, not {button!r}.")
    also = " or Gamepad.Axis" if axes else ""
    raise ValueError(
        f"The button is one of wpilib's Gamepad.Button{also}, such as Gamepad.Button.FACE_DOWN, not {button!r}."
    )


@dataclass(frozen=True)
class ControllerButton:
    """A button on a controller. Made by :func:`controller_button`.

    Attributes:
        port: The controller's number in the Driver Station, from 0.
        button: Its place, one of :data:`BUTTONS`.
        label: What's printed on it.
        pressed: Reads whether it's down now.
        connected: Reads whether the controller is plugged in.
        controller: What people call the controller, such as ``"driver"``. Empty for its number.
    """

    port: int
    button: str
    label: str
    pressed: Callable[[], bool]
    connected: Callable[[], bool]
    controller: str = ""

    @property
    def name(self) -> str:
        """The button and its controller, for the operator."""
        return f"{self.label} on {on_controller(self.port, self.controller)}"

    def to_dict(self) -> dict[str, Any]:
        """What the dashboard is told about it."""
        shown: dict[str, Any] = {"port": self.port, "button": self.button, "label": self.label}
        return shown | ({"name": self.controller} if self.controller else {})


USED_FROM = 0.2
"""How far a stick is pushed, or a trigger pulled, before it counts as used, of 1."""


def in_use(port: int, place: str) -> Callable[[], bool]:
    """Reads whether a button is down, or a stick or trigger is moved. False with no controller there.

    It only looks. Your own code reads the same controller as usual.

    Args:
        port: The controller's number in the Driver Station, from 0.
        place: One of :data:`BUTTONS` or :data:`STICKS`.
    """
    pad = wpilib.Gamepad(port)
    if place in BUTTONS:
        which = getattr(wpilib.Gamepad.Button, place.upper())
        used = lambda: pad.get_button(which)
    else:
        used = {
            "left_stick_move": lambda: math.hypot(pad.get_left_x(), pad.get_left_y()) > USED_FROM,
            "right_stick_move": lambda: math.hypot(pad.get_right_x(), pad.get_right_y()) > USED_FROM,
            "left_trigger": lambda: pad.get_left_trigger() > USED_FROM,
            "right_trigger": lambda: pad.get_right_trigger() > USED_FROM,
        }[place]
    return lambda: pad.is_connected() and used()


@or_broken
def controller_button(
    controller: Any, button: wpilib.Gamepad.Button, *, label: str = "", name: str = ""
) -> ControllerButton:
    """A button for :meth:`Checklist.run` or :meth:`Page.control`.

    Args:
        controller: The controller's number in the Driver Station, from 0, or the WPILib object your code has for it.
        button: The button: ``Gamepad.Button.FACE_DOWN`` is A on an Xbox controller.
        label: What's printed on it, such as ``"Cross"``. Left out, the Xbox name.
        name: What people call the controller, such as ``"driver"``. Left out, it's called by its number.

    Raises:
        ValueError: If there is no such button or controller.
    """
    place, port = place_of(button), port_of(controller)
    pad = wpilib.Gamepad(port)
    return ControllerButton(
        port, place, label or BUTTONS[place], lambda: pad.get_button(button), pad.is_connected, name.strip()
    )
