"""
A robot with one of everything the library does. Its flywheel and feeder are pretend, so it needs no hardware.

Start it with ``python -m robotpy sim``, and connect raptaboard to the simulator. To spin the flywheel: open the Flywheel
page, enable the robot in Utility mode, and hold A on controller 0.
"""

import commands2
import tunables
from commands2.button import CommandGamepad

import dashboard
from mechanisms import Feeder, Flywheel
from raptaboardlib import Notification, NotificationLevel, Raptaboard


class Robot(commands2.TimedCommandRobot):
    def __init__(self) -> None:
        super().__init__()
        self.flywheel, self.feeder = Flywheel(), Feeder()
        self.operator = CommandGamepad(dashboard.OPERATOR)
        self.operator.right_bumper().while_true(self.feeder.feed())

        self.auto = tunables.Selectable()
        self.auto.add_default("Do nothing", "nothing")
        self.auto.add("Drive out", "drive")
        tunables.publish("Auto", self.auto)
        self.slow = tunables.add_boolean("Slow driving", False)

        self.rb = Raptaboard()
        self.page = dashboard.flywheel_page(self.rb, self.flywheel, self.feeder)
        self.rb.add(self.page)
        feeder = dashboard.feeder_list(self.feeder)
        self.after_match = dashboard.after_match_list(self.flywheel, feeder, self.page)
        self.rb.add(self.after_match)
        dashboard.add_menus(self.rb)

    def robot_periodic(self) -> None:
        self.rb.update()

    def utility_start(self) -> None:
        self.rb.select_tab(self.page)

    def teleop_end(self) -> None:
        self.rb.offer(self.after_match)
        self.rb.send_notification(Notification(NotificationLevel.INFO, "Match over", "Time for the checklist"))
