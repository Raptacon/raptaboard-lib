"""Everything the showcase puts on the dashboard: one page, two checklists and the menus."""

import wpilib
from wpilib import CANPort, Gamepad

from mechanisms import Feeder, Flywheel
from raptaboardlib import (
    Checklist,
    Page,
    Raptaboard,
    beam_break,
    can_wiring,
    checkbox,
    choices,
    chooser,
    controller_button,
    gauge,
    graph,
    light,
    line,
    seen,
    slider,
    step,
    within,
)

SETPOINT = "/Tunables/Flywheel/setpoint"
OPERATOR = 0
"""The controller's number in the Driver Station."""

A = controller_button(OPERATOR, Gamepad.Button.FACE_DOWN)


def flywheel_page(rb: Raptaboard, flywheel: Flywheel, feeder: Feeder) -> Page:
    """Sliders, a graph, Stream Deck keys, and a button that spins the flywheel while this page is open."""
    speed = rb.publish("Flywheel/speed", flywheel.speed, unit="rpm")
    feeding = rb.publish("Feeder/running", lambda: feeder.running)

    page = Page("flywheel", "Flywheel")
    page.row(graph(speed, line(SETPOINT, "Wanted"), title="Speed", size=(6, 3)), gauge(speed, 0, 6000))
    page.row(slider(SETPOINT, 0, 6000, title="Wanted speed"), light(feeding, title="Feeder"))
    page.deck(
        choices(SETPOINT, {"Slow": 1000, "Fast": 4000}), step(SETPOINT, 100, 0, 6000), step(SETPOINT, -100, 0, 6000)
    )
    # Only in Utility mode, and only while A is held. The library sees to both.
    page.control("Spin at the wanted speed", flywheel.follow_setpoint(), button=A, limit_s=60)
    # This one is the robot's own button, bound in robot.py. The page only says what it does.
    page.hint("Feed a ball", Gamepad.Button.RIGHT_BUMPER, controller=OPERATOR, how="hold")
    return page


def feeder_list(feeder: Feeder) -> Checklist:
    """For after the feeder was repaired."""
    checklist = Checklist("feeder", "Feeder", when="repair")
    checklist.watch(
        "beam",
        "Block the feeder's beam",
        beam_break(feeder.blocked),
        "Put a hand in the feeder, and take it out again.",
        ask="Does the light say broken?",
    )
    # Any new error on the bus fails it. The operator says when they're done.
    checklist.watch(
        "wires",
        "Move the feeder's CAN wires",
        can_wiring(CANPort.CAN_S0),
        "One section at a time, and the plugs.",
        ask="Did you move them all?",
    )
    checklist.run("feed", "Run the feeder", feeder.feed(), button=A, limit_s=10, ask="Do the wheels turn inwards?")
    return checklist


def after_match_list(flywheel: Flywheel, feeder: Checklist, page: Page) -> Checklist:
    """One of every kind of step."""
    checklist = Checklist("after-match", "After a match", when="match", text="Put the robot on its stand first.")
    checklist.enter("battery", "Battery's resting voltage", unit="V", low=0, high=15)
    checklist.confirm("bumpers", "Bumpers are tight", "Pull on each corner.")
    checklist.sublist(feeder)
    checklist.watch("enable", "Enable the robot in Utility mode", seen(wpilib.RobotState.is_utility_enabled))
    checklist.run(
        "spin",
        "Spin the flywheel to 2000 rpm",
        flywheel.spin_at(2000),
        button=A,
        limit_s=20,
        check=within(flywheel.speed, 2000, tolerance=50, for_s=1.0, unit="rpm"),
        # With a question, it spins on after the check has passed, until A is let go: time to look at the graph.
        ask="Did the speed settle at 2000 rpm without swinging?",
        page=page,
    )
    return checklist


def add_menus(rb: Raptaboard) -> None:
    """What people want whatever tab is open."""
    rb.menu("Auto", chooser("/Tunables/Auto"), hint="What autonomous runs")
    rb.menu("Slow driving", checkbox("/Tunables/Slow driving"))
