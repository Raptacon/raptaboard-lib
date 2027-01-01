"""
The robot's side of raptaboard: one :class:`Raptaboard`, made in ``robot.py`` and updated once per loop.

Everything the robot shows goes through it: pages, checklists, menus, values and messages.

Example:
    .. code-block:: python

        class Robot(commands2.TimedCommandRobot):
            def __init__(self) -> None:
                super().__init__()
                self.shooter = Shooter()
                self.rb = Raptaboard()
                speed = self.rb.publish("Shooter/speed", self.shooter.speed, unit="rpm")

                page = Page("flywheel", "Flywheel")
                page.row(gauge(speed, 0, 6000))
                self.rb.add(page)

            def robot_periodic(self) -> None:
                self.rb.update()
"""

import functools
import json
from collections.abc import Callable
from typing import Any, Concatenate, ParamSpec, TypeVar

import ntcore
import wpilib

from raptaboardlib.catalog import PageError
from raptaboardlib.checklists import Checklist
from raptaboardlib.checkout import Checkout
from raptaboardlib.code_version import code_version
from raptaboardlib.elasticlib import Elastic, Notification
from raptaboardlib.menus import MenuItem, Menus
from raptaboardlib.mistakes import Mistake, Reports, first_mistake, strict
from raptaboardlib.open_page import OpenPage
from raptaboardlib.pages import FORMAT, Page
from raptaboardlib.values import ROOT, Values

DECK_TAB = "/raptaboard/Deck/SelectedTab"
"""The topic that picks the Stream Deck's tab."""

P = ParamSpec("P")
T = TypeVar("T")


def _careful(
    method: Callable[Concatenate["Raptaboard", P], T],
) -> Callable[Concatenate["Raptaboard", P], T | None]:
    """On a robot, a mistake in a call is told about, and the call does nothing."""

    @functools.wraps(method)
    def call(self: "Raptaboard", *args: P.args, **kwargs: P.kwargs) -> T | None:
        try:
            return method(self, *args, **kwargs)
        except Exception as error:
            if strict():
                raise
            self._tell(f"call {method.__name__}", f"{method.__name__}(...) did nothing", Mistake(error))
            return None

    return call


class Raptaboard:
    """Everything the robot shows on the dashboard. Make one, in the robot's ``__init__``, and keep it.

    A mistake stops tests and the simulator, saying what to fix. On a robot only what has the mistake is left out,
    with an alert and a Driver Station message.

    Args:
        instance: The NetworkTables to use, for a test of its own. Left out, the robot's. :meth:`publish` always uses
            the robot's, as WPILib's telemetry does.
        clock: Gives the time, seconds.
        code: Which code the robot has, for the checklists' reports. Left out, the git branch and commit it was deployed
            from (:mod:`raptaboardlib.code_version`). Empty for none. Your own text has to be the same each
            time the same code starts: a checklist that's going on ends when it changes.
    """

    def __init__(
        self,
        *,
        instance: ntcore.NetworkTableInstance | None = None,
        clock: Callable[[], float] = wpilib.Timer.get_monotonic_timestamp,
        code: str | None = None,
    ) -> None:
        if code is None:
            found = code_version()
            code = found.text if found else ""
        self._nt = instance or ntcore.NetworkTableInstance.get_default()
        self._clock = clock
        self._reports = Reports()
        self._stopped: set[str] = set()
        self._format = self._nt.get_integer_topic("/raptaboard/Format").publish()
        self._format.set(FORMAT)
        self._pages: dict[str, Page] = {}
        self._page_topics: dict[str, ntcore.StringPublisher] = {}
        self._values = Values(self._reports)
        self._menus = Menus(self._nt)
        self._elastic = Elastic(self._nt)
        self._open = OpenPage(self._nt, self._pages, self._reports)
        self._checkout = Checkout(self._nt, clock, code, self._reports, self._add_page, self._open.give_way)
        self._deck = self._nt.get_string_topic(DECK_TAB).publish(
            ntcore.PubSubOptions(send_all=True, keep_duplicates=True)
        )

    # Pages and checklists

    @_careful
    def add(self, page_or_list: Page | Checklist) -> None:
        """Check a page or checklist, and put it on the dashboard.

        A page is one of raptaboard's Robot pages (from version 0.8.1); :meth:`select_tab` opens it. People can start
        a checklist, and the lists in it too. The pages that go with its steps are added with it.

        After changing one, add it again: a dashboard that shows it gets the new one.

        Args:
            page_or_list: The page or checklist.

        Raises:
            PageError: If a page has no widgets, or another one has the same id.
            ChecklistError: If a list has a mistake, or another one has the same id.
        """
        if isinstance(page_or_list, Page):
            kind, there = "Page", self._pages.get(page_or_list.id) is page_or_list
        elif isinstance(page_or_list, Checklist):
            kind, there = "Checklist", page_or_list.mistake is None and self._checkout.has(page_or_list)
        else:
            raise PageError(f"add takes a Page or a Checklist, not {page_or_list!r}.")
        about = f"{kind} {page_or_list.id}"
        try:
            mistake = first_mistake([page_or_list])
            if mistake is None and isinstance(page_or_list, Checklist):
                mistake = first_mistake([*page_or_list.all_lists(), *page_or_list.pages()])
            if mistake is None:
                if isinstance(page_or_list, Page):
                    self._add_page(page_or_list)
                else:
                    self._checkout.add(page_or_list)
        except Exception as error:
            if strict():
                raise
            mistake = Mistake(error)
        if mistake is None:
            self._reports.clear(about)
            return
        title = page_or_list.title
        reason = str(mistake.error).removeprefix(f"{title}: ").removeprefix(f"{title}, ")
        self._tell(about, f'{kind} "{title}" {"not changed" if there else "left out"}', mistake, reason)

    def _add_page(self, page: Page) -> None:
        if not page.placed:
            raise PageError(f"{page.title}: add a widget before adding the page.")
        if self._pages.get(page.id, page) is not page:
            raise PageError(f"{page.title}: there is already another page with the id {page.id!r}.")
        text = json.dumps(page.to_dict(), ensure_ascii=False, allow_nan=False)
        self._open.added(page)
        if page.id not in self._page_topics:
            topic = self._nt.get_string_topic(f"/raptaboard/Pages/{page.id}")
            self._page_topics[page.id] = topic.publish_ex("json", {})
        self._page_topics[page.id].set(text)
        self._pages[page.id] = page
        page.published = True

    @_careful
    def remove(self, page: Page) -> None:
        """Take a page off the dashboard, such as when its test ends.

        It goes at once, also for someone looking at it or with its keys on
        the Stream Deck. :meth:`add` brings it back. Does nothing if it isn't there.

        Args:
            page: The page.
        """
        if not isinstance(page, Page):
            raise PageError(f"remove takes a Page, not {page!r}.")
        if self._pages.get(page.id) is page:
            del self._pages[page.id]
            self._page_topics.pop(page.id).close()
            page.published = False

    @property
    def open_page(self) -> Page | None:
        """The page raptaboard shows now, or None if it shows none of this robot's."""
        return self._open.page

    @_careful
    def offer(self, checklist: Checklist) -> None:
        """Suggest starting a checklist, after a match for example. The dashboard shows a notice; nobody has to.

        Does nothing while a run is going on: a list with a step to disable the
        robot shouldn't have itself suggested again.

        Args:
            checklist: A list that was added.

        Raises:
            ChecklistError: If it wasn't added.
        """
        if strict() or (checklist.mistake is None and self._checkout.has(checklist)):
            self._checkout.offer(checklist)

    @property
    def run(self) -> dict[str, Any]:
        """The checklist run as raptaboard last sent it, or empty. An earlier answer is in its ``results``."""
        return self._checkout.run

    # Everything else

    def publish(self, name: str, function: Callable[[], Any], *, unit: str = "") -> str:
        """Send what a function returns, on every :meth:`update`.

        It goes through WPILib's telemetry, so it's in the robot's log too when that is on.

        Args:
            name: Its name, such as ``"Shooter/speed"``.
            function: Called every loop, such as ``self.shooter.speed``, without brackets. It returns a number, a
                boolean, text, a list of one of those, or a WPILib type such as a ``Pose2d``.
            unit: A number's unit, such as ``"rpm"``, for widgets to show and convert.

        Returns:
            The topic, for widgets: ``"/Telemetry/Shooter/speed"``. It isn't the value.

        Raises:
            PageError: If there's one with this name already, or `function` isn't one.
        """
        try:
            if (mistake := first_mistake([name, function, unit])) is None:
                return self._values.add(name, function, unit)
        except Exception as error:
            if strict():
                raise
            mistake = Mistake(error)
        self._tell(f"value {name}", f'Value "{name}" left out', mistake)
        # Widgets for it can stay: they show nothing.
        return f"{ROOT}/{name}"

    @_careful
    def menu(self, title: str, item: MenuItem, *, hint: str = "", row: int = 3, warn: bool = False) -> None:
        """Show a menu, checkbox or label at the top of raptaboard's window, or change the one with this title.

        Adding the same one again does nothing, so it can be called every loop. Picking or ticking one must never
        move the robot: see ``raptaboardlib/menus.py``.

        Args:
            title: Its short name, such as ``"Auto"``.
            item: What it shows: :func:`~raptaboardlib.menus.chooser`, :func:`~raptaboardlib.menus.checkbox` or
                :func:`~raptaboardlib.menus.info`.
            hint: More about it, shown when the mouse is on it.
            row: 3, the robot's own row, or one of raptaboard's: 1, before the
                connection, or 2, after the lock and the bell.
            warn: Draw it in orange, as something to look at.

        Raises:
            PageError: If the title or hint is too long, there's no such row, or the row is full.
        """
        about = f"menu {title}"
        try:
            if (mistake := first_mistake([item])) is None:
                self._menus.add(title, item, hint, row, warn)
                self._reports.clear(about)
                return
        except Exception as error:
            if strict():
                raise
            mistake = Mistake(error)
        self._tell(about, f'Menu "{title}" left out', mistake, str(mistake.error).removeprefix(f"{title}: "))

    @_careful
    def remove_menu(self, title: str) -> None:
        """Take a menu, checkbox or label away. Does nothing if it isn't there.

        Args:
            title: The title it was added with.
        """
        self._menus.remove(title)

    @_careful
    def select_tab(self, tab: str | int | Page) -> None:
        """Show a tab, such as a page when its test is picked. Call it once each time, not every loop.

        It opens at once, unless someone is in the middle of something there or has turned
        off "Robot code can switch tabs". People can look at another tab afterwards. :meth:`remove` takes them back
        from a page to the tab they were on.

        Args:
            tab: A page that was added, or a tab's name, or its place counted from 0.

        Raises:
            PageError: If the page wasn't added.
        """
        if isinstance(tab, Page):
            if self._pages.get(tab.id) is not tab:
                if tab.mistake is not None:
                    return
                raise PageError(f"{tab.title}: add the page before selecting it.")
            # By its topic, as a tab in someone's layout can have the page's title.
            self._elastic.select_tab(f"/raptaboard/Pages/{tab.id}")
        else:
            self._elastic.select_tab(_tab_name(tab))

    @_careful
    def select_deck_tab(self, tab: str | int) -> None:
        """Show a tab on the Stream Deck.

        Args:
            tab: The Deck tab's name, or its place.
        """
        self._deck.set(_tab_name(tab))

    @_careful
    def send_notification(self, notification: Notification) -> None:
        """Show a message over the dashboard.

        Args:
            notification: The message (:class:`~raptaboardlib.elasticlib.Notification`).
        """
        self._elastic.send_notification(notification)

    def update(self) -> None:
        """Send and read everything once. Call it every loop, in ``robot_periodic``. If it stops, so do the motors."""
        self._part("Values", self._values.update)
        # Before the pages, whose buttons give way to a checklist's step.
        self._part("Checklists", self._checkout.update)
        self._part("Page buttons", lambda: self._open.update(self._clock()))

    def _part(self, name: str, work: Callable[[], None]) -> None:
        if name in self._stopped:
            return
        try:
            work()
        except Exception as error:
            if strict():
                raise
            # Not tried again until the code restarts, as motors would start and stop with each try.
            self._stopped.add(name)
            self._tell(f"part {name}", f"{name} stopped until the robot's code restarts", Mistake(error))
            for release in (self._checkout.release, self._open.release):
                try:
                    release()
                except Exception as also:
                    self._tell(f"release {name}", "Stopping the motors failed", Mistake(also))

    def _tell(self, about: str, what: str, mistake: Mistake, reason: str = "") -> None:
        self._reports.tell(about, f"{what}: {reason or mistake.error}", mistake.line)


def _tab_name(tab: str | int) -> str:
    if isinstance(tab, bool) or not isinstance(tab, (str, int)):
        raise PageError(f"A tab is its name or its number, not {tab!r}.")
    return str(tab)
