"""
The robot's side of raptaboard: dashboard pages, Stream Deck keys, checklists and menus, from robot code.

Make one :class:`Raptaboard` in ``robot.py`` and call its ``update()`` every loop. Describe a page, then add it:

    >>> from raptaboardlib import Page, Raptaboard, choices, gauge, graph, line, slider, step
    >>> rb = Raptaboard()
    >>> speed, setpoint = rb.publish("Flywheel/speed", lambda: 1500.0, unit="rpm"), "/Tunables/Flywheel/setpoint"
    >>> page = Page("flywheel", "Flywheel")
    >>> page.row(graph(speed, line(setpoint, "Wanted"), title="Speed", size=(6, 3)))
    >>> page.row(slider(setpoint, 0, 6000, title="Setpoint"), gauge(speed, 0, 6000))
    >>> page.deck(choices(setpoint, {"Off": 0, "2000": 2000}), step(setpoint, 100), step(setpoint, -100))
    >>> rb.add(page)

It's then a tab in raptaboard, shown by its "Robot pages" checkbox (from version 0.8.1). ``page.save("flywheel.json")``
writes a layout file instead, which raptaboard opens like any other, with no robot.

A page is ordinary Python, so a loop can make one row per swerve module. A mistake (a misspelled setting, two widgets
on top of each other) fails in ``python -m robotpy test`` instead of at an event.

A checklist takes the pit crew through checking the robot, one step at a time.
Some steps ask a person, and some the robot decides by watching its sensors:

    >>> from raptaboardlib import Checklist, beam_break
    >>> after_match = Checklist("after-match", "After match", when="match")
    >>> after_match.confirm("look", "Nothing loose or bent")
    >>> after_match.watch("beam", "Block the feeder's beam", beam_break(lambda: False), ask="Does it show broken?")
    >>> rb.add(after_match)

A step can also run motors while someone holds a controller button, and nothing else can
use that subsystem meanwhile (:meth:`Checklist.run`). A page can have such buttons
too, there while it's the one open in raptaboard (:meth:`Page.control`), or only say what
the buttons and sticks you've bound yourself do (:meth:`Page.hint`).

A menu, checkbox or label can also go at the top of raptaboard's window, there
whatever tab is open (``raptaboardlib/menus.py``):

    >>> from raptaboardlib import chooser
    >>> rb.menu("Auto", chooser("/Tunables/Auto mode"))

Everything else ``rb`` does is in ``raptaboardlib/raptaboard.py``, and every check in ``raptaboardlib/checks.py``.
Code that uses Elastic's library changes only its import, to ``from raptaboardlib import elasticlib``.
"""

from raptaboardlib import elasticlib
from raptaboardlib.catalog import PageError
from raptaboardlib.checklists import Checklist, ChecklistError
from raptaboardlib.checks import (
    beam_break,
    can_wiring,
    check_while,
    debounced,
    moved,
    no_can_errors,
    no_change,
    no_dropouts,
    no_flicker,
    no_increase,
    pressed,
    seen,
    sensor_wiring,
    start_from_cleared,
    through_range,
    triggered,
    triggered_and_released,
    triggered_for,
    watch_until_done,
    within,
)
from raptaboardlib.controls import controller_button
from raptaboardlib.deck import choices, hold_key, set_key, step, toggle_key
from raptaboardlib.elasticlib import Notification, NotificationLevel
from raptaboardlib.menus import MenuItem, checkbox, chooser, info
from raptaboardlib.pages import Layout, Page
from raptaboardlib.raptaboard import Raptaboard
from raptaboardlib.widgets import (
    Widget,
    camera,
    command,
    field,
    gauge,
    graph,
    heading,
    label,
    light,
    line,
    number,
    pid,
    slider,
    switch,
    table,
    text,
    toggle_button,
    widget,
)

__all__ = [
    "Checklist",
    "ChecklistError",
    "Layout",
    "MenuItem",
    "Notification",
    "NotificationLevel",
    "Page",
    "PageError",
    "Raptaboard",
    "Widget",
    "beam_break",
    "camera",
    "can_wiring",
    "check_while",
    "checkbox",
    "choices",
    "chooser",
    "command",
    "controller_button",
    "debounced",
    "elasticlib",
    "field",
    "gauge",
    "graph",
    "heading",
    "hold_key",
    "info",
    "label",
    "light",
    "line",
    "moved",
    "no_can_errors",
    "no_change",
    "no_dropouts",
    "no_flicker",
    "no_increase",
    "number",
    "pid",
    "pressed",
    "seen",
    "sensor_wiring",
    "set_key",
    "slider",
    "start_from_cleared",
    "step",
    "switch",
    "table",
    "text",
    "through_range",
    "toggle_button",
    "toggle_key",
    "triggered",
    "triggered_and_released",
    "triggered_for",
    "watch_until_done",
    "widget",
    "within",
]
