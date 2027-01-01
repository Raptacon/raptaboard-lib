"""
The flywheel and the feeder. Their motors are pretend, so this runs in the simulator with nothing plugged in.

On a real robot, ``volts`` would go to a motor controller, and the speed would come from its encoder.
"""

import commands2
import tunables
import wpilib


class Flywheel(commands2.Subsystem):
    """Spins up to a speed, in rpm."""

    def __init__(self) -> None:
        super().__init__()
        self.setpoint = tunables.add_double("Flywheel/setpoint", 2000.0)
        self._volts = 0.0
        self._rpm = 0.0

    def speed(self) -> float:
        return self._rpm

    def spin_at(self, rpm: float) -> commands2.Command:
        # Ending the command has to stop the motor. raptaboard's rules for motors rely on it.
        return self.run_end(lambda: self._control(rpm), self._stop)

    def follow_setpoint(self) -> commands2.Command:
        return self.run_end(lambda: self._control(self.setpoint.get()), self._stop)

    def _control(self, rpm: float) -> None:
        self._volts = max(0.0, min(12.0, rpm / 500 + (rpm - self._rpm) * 0.01))

    def _stop(self) -> None:
        self._volts = 0.0

    def simulation_periodic(self) -> None:
        """A pretend motor: 500 rpm for each volt, once it's up to speed."""
        self._rpm += (self._volts * 500 - self._rpm) * 0.04


class Feeder(commands2.Subsystem):
    """Pushes a ball into the flywheel, past a beam break sensor on DIO 0."""

    def __init__(self) -> None:
        super().__init__()
        self._beam = wpilib.DigitalInput(0)
        self.running = False

    def blocked(self) -> bool:
        # The sensor reads false when something is in the beam.
        return not self._beam.get()

    def feed(self) -> commands2.Command:
        return self.start_end(lambda: self._run(True), lambda: self._run(False))

    def _run(self, on: bool) -> None:
        self.running = on
