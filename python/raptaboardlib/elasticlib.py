"""
Choosing a tab and sending notifications, with the names and behavior of Elastic's own ``elasticlib.py``.

Code that uses that file only changes its import, and works with both dashboards::

    from raptaboardlib import elasticlib

    elasticlib.select_tab("Climb")
    elasticlib.send_notification(elasticlib.Notification(title="Battery low"))

New code can use the same two on :class:`~raptaboardlib.raptaboard.Raptaboard`.

The names are from ElasticLib, part of the Elastic dashboard by Gold87 and other contributors (MIT license).
"""

import json
from enum import Enum

import ntcore

SELECTED_TAB = "/Elastic/SelectedTab"
NOTIFICATIONS = "/Elastic/RobotNotifications"


class NotificationLevel(Enum):
    """How serious a notification is, which picks its color and icon."""

    INFO = "INFO"
    WARNING = "WARNING"
    ERROR = "ERROR"


class Notification:
    """A message over the dashboard.

    Args:
        level: How serious it is.
        title: Its title.
        description: The text under it.
        display_time: How long it shows, milliseconds. 0 stays until it's closed.
        width: Its width, pixels.
        height: Its height, pixels. -1 fits the text.

    Example:
        >>> Notification(NotificationLevel.WARNING, "Battery low").to_json()
        '{"level": "WARNING", "title": "Battery low", "description": "", "displayTime": 3000, "width": 350.0, "height": -1.0}'
    """

    def __init__(
        self,
        level: NotificationLevel = NotificationLevel.INFO,
        title: str = "",
        description: str = "",
        display_time: int = 3000,
        width: float = 350,
        height: float = -1,
    ) -> None:
        self.level = level
        self.title = title
        self.description = description
        self.display_time = display_time
        self.width = width
        self.height = height

    def to_json(self) -> str:
        """The message as both dashboards read it.

        Elastic reads the time only as a whole number, and the sizes only with a decimal point.
        """
        return json.dumps(
            {
                "level": NotificationLevel(self.level).value,
                "title": self.title,
                "description": self.description,
                "displayTime": int(self.display_time),
                "width": float(self.width),
                "height": float(self.height),
            },
            ensure_ascii=False,
        )


class Elastic:
    """Sends both, on one NetworkTables.

    Args:
        nt: The NetworkTables to use.
    """

    def __init__(self, nt: ntcore.NetworkTableInstance) -> None:
        # Asking for the same tab twice counts twice.
        every = ntcore.PubSubOptions(send_all=True, keep_duplicates=True)
        self._tab = nt.get_string_topic(SELECTED_TAB).publish(every)
        self._notification = nt.get_string_topic(NOTIFICATIONS).publish(every)

    def select_tab(self, tab: str) -> None:
        """Show a tab, by its name or its number as text."""
        self._tab.set(tab)

    def send_notification(self, notification: Notification) -> None:
        """Show a message."""
        self._notification.set(notification.to_json())


_usual: Elastic | None = None
"""For the functions below. A topic goes away with its publisher, so it's kept."""


def _elastic() -> Elastic:
    global _usual
    if _usual is None:
        _usual = Elastic(ntcore.NetworkTableInstance.get_default())
    return _usual


def send_notification(notification: Notification) -> None:
    """Show a message over the dashboard.

    Args:
        notification: The message.
    """
    try:
        _elastic().send_notification(notification)
    except Exception as error:  # As ElasticLib does: a message is never worth stopping for.
        print(f"Error serializing notification: {error}")


def select_tab(tab_name: str) -> None:
    """Show the dashboard's tab with this name. A name that isn't there changes nothing.

    Args:
        tab_name: The tab's name. A number, as text, is the tab's place, counted from 0.
    """
    _elastic().select_tab(tab_name)


def select_tab_index(tab_index: int) -> None:
    """Show the dashboard's tab at this place.

    Args:
        tab_index: Its place, counted from 0. One past the last tab changes nothing.
    """
    select_tab(str(tab_index))
