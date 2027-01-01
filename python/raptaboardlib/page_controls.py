"""
Runs the motors of a page's controls (:meth:`Page.control`), and keeps everything else off them.

You don't need this file to make a page, and using it is a choice: a page can also just say what
your own buttons do (:meth:`Page.hint`), which runs nothing. :class:`~raptaboardlib.open_page.OpenPage`
calls :class:`PageMotors` every loop, with the page that's open in raptaboard.
"""

from dataclasses import dataclass
from typing import TYPE_CHECKING, Any

import commands2

from raptaboardlib.catalog import PageError
from raptaboardlib.controls import ControllerButton
from raptaboardlib.failures import Failures
from raptaboardlib.motors import (
    LOOPS_WITHOUT_WORD,
    Others,
    Owner,
    in_the_way,
    may_run,
    to_do_first,
    unplugged,
)

if TYPE_CHECKING:
    from raptaboardlib.pages import Page

LONGEST_S = 600.0
"""The longest ``limit_s``, seconds."""


@dataclass(frozen=True)
class Control:
    """One of a page's buttons. Made by :meth:`Page.control`."""

    title: str
    command: commands2.Command
    button: ControllerButton
    limit_s: float
    toggle: bool

    def to_dict(self) -> dict[str, Any]:
        """What the dashboard is told about it."""
        return {
            "title": self.title,
            "control": "toggle" if self.toggle else "hold",
            "controller": self.button.to_dict(),
            "limit_s": self.limit_s,
        }


class Controls:
    """Everything one page's buttons run.

    Attributes:
        page: The page.
        all: Its controls, in the order they were added.
        owner: The command that has their subsystems while the page is open.
    """

    def __init__(self, page: "Page") -> None:
        self.page = page
        self.all: list[Control] = []
        self.owner = Owner(f"Page: {page.title}")
        self._has_idle = False

    def add(
        self,
        title: str,
        command: commands2.Command,
        button: ControllerButton,
        limit_s: float,
        toggle: bool,
        also_own: tuple[commands2.Subsystem, ...],
    ) -> None:
        """Add a control. The arguments are :meth:`Page.control`'s."""
        where = f"{self.page.title}, control {title!r}"
        if not title.strip():
            raise PageError(f"{self.page.title}: a control needs a title.")
        if not 0 < limit_s <= LONGEST_S:
            raise PageError(f"{where}: limit_s has to be more than 0 and at most {LONGEST_S:g} s, not {limit_s}.")
        if not command.get_requirements():
            raise PageError(f"{where}: its command has no subsystem, so nothing would keep other commands off it.")
        for other in self.all:
            if (other.button.port, other.button.button) == (button.port, button.button):
                raise PageError(f"{where}: {button.name} is already for {other.title!r}.")
        self._take(where, command, also_own)
        self.all.append(Control(title.strip(), command, button, float(limit_s), toggle))

    def set_idle(self, command: commands2.Command) -> None:
        """Set what runs between presses."""
        where = f"{self.page.title}, idle"
        if self._has_idle:
            raise PageError(f"{where}: it has one already.")
        self._take(where, command, ())
        self.owner.set_idle(command)
        self._has_idle = True

    def _take(self, where: str, command: commands2.Command, also_own: tuple[commands2.Subsystem, ...]) -> None:
        try:
            self.owner.add(command, also_own=also_own)
        except commands2.IllegalCommandUse as error:
            raise PageError(f"{where}: its command is used somewhere else too. Make a new one for the page.") from error


class PageMotors:
    """Runs what the open page's buttons ask for.

    Args:
        failures: Told when a command fails on a robot.
    """

    def __init__(self, failures: Failures) -> None:
        self._failures = failures
        self._others = Others("a page's button")
        self._up: Controls | None = None
        self._down: set[Control] = set()
        """The buttons that have to be let go before they count."""
        self._running: Control | None = None
        self._ran_from = 0.0
        self._why_stopped = ""
        self._wait = 0

    def give_way(self) -> None:
        """A checklist's step needs its motors now: stop, and wait until it's done."""
        self._wait = LOOPS_WITHOUT_WORD
        self.release()

    def look(self, page: "Page | None", now: float) -> dict[str, Any]:
        """Decide what runs. Call this every loop.

        Args:
            page: The page that's open, or None.
            now: The time, seconds.

        Returns:
            What the dashboard is told.
        """
        self._wait = max(0, self._wait - 1)
        controls = None if page is None or page.controls is None or not page.controls.all else page.controls
        if controls is not self._up:
            self.release()
            self._up, self._down = controls, set() if controls is None else set(controls.all)
            self._why_stopped = ""
        if controls is None:
            return {}
        if self._wait:
            return self._blocked("The checklist's step has the motors now")
        if not may_run():
            return self._blocked(to_do_first(*(control.button for control in controls.all)))
        if controls.owner.lost:
            self._stop("Something else stopped it")
        if not controls.owner.is_scheduled():
            controls.owner.schedule()
            if not controls.owner.is_scheduled():
                return self._blocked(in_the_way(controls.owner))
            self._others.watch(True)
        self._press(controls, now)
        controls.owner.move(None if self._running is None else self._running.command)
        self._others.look(self._running is not None)
        return self._says(controls)

    def _press(self, page: Controls, now: float) -> None:
        there = {control for control in page.all if control.button.connected()}
        pressed = {control for control in there if control.button.pressed()}
        new = [control for control in page.all if control in pressed and control not in self._down]
        # A controller plugged back in starts nothing either.
        self._down = pressed | (set(page.all) - there)
        running = self._running
        if running is None:
            if new:
                self._running, self._ran_from, self._why_stopped = new[0], now, ""
                self._failures.clear(f'{page.page.title}, "{new[0].title}"')
        elif running not in there:
            self._stop("Its controller was unplugged")
        elif running.toggle and running in new or not running.toggle and running not in pressed:
            self._stop("")
        elif page.owner.failed:
            about = f'{page.page.title}, "{running.title}"'
            self._failures.tell(about, f"{about} stopped: its command failed: {page.owner.failed}")
            self._stop(f"{running.title}: its command failed: {page.owner.failed}")
        elif page.owner.finished:
            self._stop(f"{running.title}: done")
        elif now - self._ran_from >= running.limit_s:
            self._stop(f"Stopped after {running.limit_s:g} s")

    def _says(self, page: Controls) -> dict[str, Any]:
        running = self._running
        also = f"Also started: {', '.join(self._others.names)}" if self._others.names else ""
        if running is not None:
            does = (
                f"Press {running.button.name} to stop" if running.toggle else f"Let go of {running.button.name} to stop"
            )
            return self._state_of("running", f"{running.title}. {does}", also) | {"running": page.all.index(running)}
        plug = " and ".join(unplugged(control.button for control in page.all))
        held = next((c for c in page.all if c in self._down and c.button.connected()), None)
        if held is not None:
            return self._state_of("blocked", self._why_stopped, f"Let go of {held.button.name} first", also)
        if not any(control.button.connected() for control in page.all):
            return self._state_of("blocked", self._why_stopped, f"Plug in {plug}")
        says = self._why_stopped or "Ready: the buttons work now"
        return self._state_of("ready", says, f"Plug in {plug} for the rest" if plug else "", also)

    def _blocked(self, why: str) -> dict[str, Any]:
        assert self._up is not None
        self.release()
        # One held through this starts nothing afterwards.
        self._down, self._why_stopped = set(self._up.all), ""
        return self._state_of("blocked", why)

    def _state_of(self, phase: str, *says: str) -> dict[str, Any]:
        assert self._up is not None
        return {"page": self._up.page.id, "phase": phase, "message": ". ".join(each for each in says if each)}

    def _stop(self, why: str) -> None:
        self._running, self._why_stopped = None, why

    def release(self) -> None:
        """Stop, and give the subsystems back to the robot's own commands."""
        self._running = None
        self._others.watch(False)
        if self._up is not None:
            if self._up.owner.is_scheduled():
                self._up.owner.release()
            self._up.owner.lost = False
