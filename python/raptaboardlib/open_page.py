"""
The page raptaboard shows now: runs its controls, and says which of its hints are in use.

You don't need this file to make a page. :class:`~raptaboardlib.raptaboard.Raptaboard` uses it.

raptaboard says which page is open on ``/raptaboard/OpenPage``. The robot decides the rest, and says it on
``/raptaboard/PageControls``. Holding a button goes through the Driver Station, never the dashboard. When raptaboard
closes, no page is open and the motors stop.

Lighting a hint is only reading: it owns nothing and works in any mode.
"""

import json
from typing import TYPE_CHECKING, Any

import ntcore

from raptaboardlib.failures import Failures
from raptaboardlib.pages import Page

if TYPE_CHECKING:
    from raptaboardlib.page_controls import PageMotors

OPEN_PAGE = "/raptaboard/OpenPage"
"""The dashboard's topic for the id of the page it shows. Empty for none."""

STATE = "/raptaboard/PageControls"
"""The robot's topic for what the open page's controls do."""


class OpenPage:
    """Watches which page is open.

    Args:
        nt: The NetworkTables to use.
        pages: The pages on the dashboard, by id.
        failures: Told when a control's command fails on a robot.
    """

    def __init__(self, nt: ntcore.NetworkTableInstance, pages: dict[str, Page], failures: Failures) -> None:
        self._pages, self._failures = pages, failures
        self._open = nt.get_string_topic(OPEN_PAGE).subscribe("")
        self._state = nt.get_string_topic(STATE).publish_ex("json", {})
        self._sent = ""
        self._motors: PageMotors | None = None

    @property
    def page(self) -> Page | None:
        """The page raptaboard shows, if it's one of these."""
        # Once raptaboard has gone, so has its topic.
        return self._pages.get(self._open.get()) if self._open.get_topic().exists() else None

    def added(self, page: Page) -> None:
        """A page came, perhaps with controls."""
        if page.controls is not None and self._motors is None:
            # Here, not at the top: a team without commands2 can still have pages with no controls.
            from raptaboardlib.page_controls import PageMotors

            self._motors = PageMotors(self._failures)

    def give_way(self) -> None:
        """A checklist's step needs its motors now."""
        if self._motors is not None:
            self._motors.give_way()

    def release(self) -> None:
        """Stop the motors."""
        if self._motors is not None:
            self._motors.release()

    def update(self, now: float) -> None:
        """One loop.

        Args:
            now: The time, seconds.
        """
        page = self.page
        state: dict[str, Any] = {} if self._motors is None else self._motors.look(page, now)
        pressed = [] if page is None else page.hints_in_use()
        if page is not None and pressed:
            state |= {"page": page.id, "pressed": pressed}
        text = json.dumps(state, ensure_ascii=False)
        if text != self._sent:
            self._state.set(text)
            self._sent = text
