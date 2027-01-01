"""
The smallest useful robot: a page and a checklist for raptaboard. It needs no hardware.

Start it with ``python -m robotpy sim``, and connect raptaboard to the simulator.
"""

import tunables
import wpilib

from raptaboardlib import Checklist, Page, Raptaboard, graph, slider, within


class Robot(wpilib.TimedRobot):
    def __init__(self) -> None:
        super().__init__()
        self.rb = Raptaboard()

        # A number that the dashboard can change. Robot code reads it with self.top_speed.get().
        self.top_speed = tunables.add_double("Top speed", 0.5)
        battery = self.rb.publish("Battery", wpilib.RobotController.get_battery_voltage, unit="V")

        # In raptaboard, turn on "Robot pages" to see it.
        page = Page("driving", "Driving")
        page.row(graph(battery, size=(6, 3)))
        page.row(slider("/Tunables/Top speed", 0, 1))
        self.rb.add(page)

        # In raptaboard, press "Checklists" to start it.
        before = Checklist("before-match", "Before a match", when="match")
        before.confirm("bumpers", "Bumpers are tight", "Pull on each corner.")
        before.watch(
            "battery",
            "The battery is charged",
            within(wpilib.RobotController.get_battery_voltage, 12.75, tolerance=0.75, unit="V"),
            limit_s=10,
        )
        self.rb.add(before)

    def robot_periodic(self) -> None:
        self.rb.update()
