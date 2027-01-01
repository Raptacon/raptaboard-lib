"""
What happens when one of the robot's own functions fails while it runs: a sensor that can't be read, for example.

**In tests and the simulator** the error stops the program, as any other. **On a robot** the rest goes on, and an alert and a
Driver Station message say what failed. That's only for what fails while running. A page or checklist that can't be right
is an ordinary error everywhere, as the tests find it before the robot does.

You don't need this file to use the library.
"""

import wpilib
from wpiutil import Alert


def strict() -> bool:
    """Whether a failure stops the program: everywhere but on a real robot."""
    return not wpilib.RobotBase.is_real()


class Failures:
    """What fails now, as alerts for the dashboard, and messages for the Driver Station."""

    def __init__(self) -> None:
        self._alerts: dict[str, Alert] = {}
        self._said: set[str] = set()

    def tell(self, about: str, text: str) -> None:
        """Say that something fails. The alert stays until :meth:`clear`; the Driver Station is told once.

        Args:
            about: What it's about, such as ``value Shooter/speed``. It has one alert, with the newest text.
            text: The message.
        """
        alert = self._alerts.get(about)
        if alert is None:
            alert = self._alerts[about] = Alert(text, Alert.Level.MEDIUM)
            alert.set(True)
        else:
            alert.set_text(text)
        # One that comes and goes, such as a loose wire, would fill the Driver Station.
        if about not in self._said:
            self._said.add(about)
            wpilib.report_error(f"raptaboard: {text}", True)

    def clear(self, about: str) -> None:
        """It works now."""
        alert = self._alerts.pop(about, None)
        if alert is not None:
            alert.close()
