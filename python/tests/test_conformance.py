"""
Plays the shared tests in ``conformance/``, which say what the library does in every language. Its README explains them.

They use WPILib's real command scheduler, Driver Station and controller simulation, and NetworkTables.

Tests written by Claude.
"""

import json
from pathlib import Path

import commands2
import hal
import ntcore
import pytest
import wpilib
from commands2.button import Trigger
from wpilib import Gamepad
from wpilib.simulation import DriverStationSim, GamepadSim, pause_timing, resume_timing, step_timing

from raptaboardlib import (
    Checklist,
    Page,
    Raptaboard,
    beam_break,
    can_wiring,
    check_while,
    checks,
    controller_button,
    debounced,
    label,
    moved,
    no_can_errors,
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

FOLDER = Path(__file__).parents[2] / "conformance"
LOOP_S, SETTLED_S, LAST_S = 0.02, 0.1, 0.5
MODES = {
    "utility": hal.RobotMode.UTILITY,
    "teleop": hal.RobotMode.TELEOPERATED,
    "auto": hal.RobotMode.AUTONOMOUS,
}
AT_FIRST = {
    "mode": "utility",
    "enabled": False,
    "fms": False,
    "button": False,
    "plugged_in": True,
    "sensor": 0,
    "can": [0, 0, 0],
    "open": True,
    "dashboard": True,
    "answered": False,
    "own_button": False,
    "taken": False,
    "updates": True,
}


def cases():
    for file in ("motors", "checks"):
        for case in json.loads((FOLDER / f"{file}.json").read_text(encoding="utf-8")):
            for kind in ("step", "page"):
                if kind in case:
                    yield pytest.param(case, kind, id=f"{file}: {case['name']} ({kind})")


class Mechanism(commands2.Subsystem):
    """Its motor does what the command that runs is called."""

    def __init__(self):
        super().__init__()
        self.motor = "off"
        self.set_default_command(self.command("default"))

    def command(self, name, keep=False):
        def stop(interrupted):
            self.motor = "off"

        made = commands2.FunctionalCommand(
            lambda: None, lambda: setattr(self, "motor", name), stop, lambda: False, self
        )
        refuse = commands2.InterruptionBehavior.CANCEL_INCOMING
        return made.with_interrupt_behavior(refuse) if keep else made


class Robot:
    """One step or page button, and the inputs of its timeline."""

    def __init__(self, nt, kind, about):
        self.nt, self.kind = nt, kind
        self.inputs = dict(AT_FIRST)
        self.scheduler = commands2.CommandScheduler.get_instance()
        self.mechanism = Mechanism()
        Trigger(lambda: self.inputs["taken"]).while_true(self.mechanism.command("taken", keep=True))
        Trigger(lambda: self.inputs["own_button"]).while_true(self.mechanism.command("own_button"))
        self.pad = GamepadSim(wpilib.Gamepad(0))
        self.rb = Raptaboard(instance=nt, code="")
        self.turn = 0
        self.topic = None
        self.says = nt.get_string_topic(
            "/raptaboard/Checklists/Step" if kind == "step" else "/raptaboard/PageControls"
        ).subscribe("{}")
        getattr(self, f"_add_{kind}")(dict(about))
        for name in self.inputs:
            self._apply(name)

    def _sensor(self):
        return self.inputs["sensor"]

    def _check(self, about):
        sticky = {"sticky": True} if about.pop("sticky", False) else {}
        sensor, can = self._sensor, wpilib.CANPort.CAN_S0
        for name, given in about.pop("filter", {}).items():
            sensor = {"debounced": debounced}[name](sensor, *given)
        guards = [
            {
                "no_flicker": lambda changes=2, within_s=1: no_flicker(
                    self._sensor, changes=changes, within_s=within_s
                ),
                "no_increase": lambda: no_increase("Errors", self._sensor),
                "no_can_errors": lambda: no_can_errors(can),
            }[name](*given)
            for name, given in about.pop("guards", {}).items()
        ]
        cleared = about.pop("cleared", None)
        ((name, given),) = about.pop("check").items()
        if name == "watch_until_done":
            return watch_until_done(*guards)
        check = {
            "within": lambda: within(sensor, given[0], tolerance=given[1], unit="rpm"),
            "moved": lambda: moved(sensor, at_least=given[0], unit="turns"),
            "through_range": lambda: through_range(sensor, *given, unit="turns"),
            "seen": lambda: seen(sensor),
            "triggered": lambda: triggered(sensor),
            "triggered_for": lambda: triggered_for(sensor, *given),
            "triggered_and_released": lambda: triggered_and_released(sensor, **sticky),
            "beam_break": lambda: beam_break(sensor, **sticky),
            "pressed": lambda: pressed(sensor, **sticky),
            "sensor_wiring": lambda: sensor_wiring(sensor),
            "can_wiring": lambda: can_wiring(can),
        }[name]()
        if cleared is not None:
            check = start_from_cleared(check, lambda: self._sensor() == cleared)
        return check_while(check, *guards) if guards else check

    def _motor(self, about):
        """What a step and a page have in common."""
        return {
            "button": controller_button(0, Gamepad.Button.FACE_DOWN),
            "limit_s": about.pop("limit", 5),
            "toggle": about.pop("toggle", False),
        }

    def _add_step(self, about):
        checklist = Checklist("test", "Test")
        check = self._check(about) if "check" in about else None
        ask = "Well?" if about.pop("ask", False) else ""
        if about.pop("command", False):
            idle = self.mechanism.command("idle") if about.pop("idle", False) else None
            command = self.mechanism.command("on")
            checklist.run("step", "Step", command, check=check, ask=ask, idle=idle, **self._motor(about))
        else:
            checklist.watch("step", "Step", check, ask=ask, limit_s=about.pop("limit", None))
        assert not about, f"this runner doesn't know {about}"
        self.rb.add(checklist)

    def _add_page(self, about):
        page = Page("test", "Test")
        page.row(label("Test"))
        if about.pop("idle", False):
            page.idle(self.mechanism.command("idle"))
        page.control("On", self.mechanism.command("on"), **self._motor(about))
        assert not about, f"this runner doesn't know {about}"
        self.rb.add(page)

    def apply(self, inputs):
        """The inputs of one entry."""
        for name, value in inputs.items():
            if name == "cancel_all":
                self.scheduler.cancel_all()
                continue
            assert name in self.inputs, f"this runner doesn't know {name}"
            self.inputs[name] = value
            self._apply(name)

    def _apply(self, name):
        value = self.inputs[name]
        if name == "mode":
            DriverStationSim.set_robot_mode(MODES[value])
        elif name == "enabled":
            DriverStationSim.set_enabled(value)
        elif name == "fms":
            DriverStationSim.set_fms_attached(value)
        elif name in ("button", "plugged_in"):
            there = self.inputs["plugged_in"]
            self.pad.set_buttons_available(0x7FFF if there else 0)
            self.pad.set_axes_available(0x3F if there else 0)
            self.pad.set_povs_available(1 if there else 0)
            self.pad.set_face_down_button(there and self.inputs["button"])
        elif name in ("open", "dashboard", "answered"):
            self.turn += name == "open" and value
            self._dashboard()

    def _dashboard(self):
        """What raptaboard sends."""
        if not self.inputs["dashboard"]:
            if self.topic is not None:
                self.topic.close()
                self.topic = None
            return
        if self.topic is None:
            name = "Checklists/Run" if self.kind == "step" else "OpenPage"
            every = ntcore.PubSubOptions(send_all=True)
            self.topic = self.nt.get_string_topic(f"/raptaboard/{name}").publish_ex(
                "json" if self.kind == "step" else "string", {}, every
            )
        if self.kind == "page":
            self.topic.set("test" if self.inputs["open"] else "")
            return
        run = {"id": "run", "turn": self.turn, "path": ["test"], "step": "step"}
        self.topic.set(json.dumps(run | {"open": self.inputs["open"], "answered": self.inputs["answered"]}))

    def loop(self):
        step_timing(LOOP_S)
        DriverStationSim.notify_new_data()
        self.scheduler.run()
        if self.inputs["updates"]:
            self.rb.update()

    def found(self, names):
        says = json.loads(self.says.get())
        return {name: self.mechanism.motor if name == "motor" else says.get(name) for name in names}


@pytest.fixture
def simulation(nt):
    """WPILib's simulation as new, and again afterwards, with time that only moves with the loops."""
    commands2.CommandScheduler.reset_instance()
    hal.initialize()
    wpilib.RobotState.observe_user_program_starting()
    DriverStationSim.reset_data()
    DriverStationSim.set_ds_attached(True)
    pause_timing()
    yield nt
    commands2.CommandScheduler.get_instance().cancel_all()
    commands2.CommandScheduler.reset_instance()
    resume_timing()
    DriverStationSim.reset_data()
    DriverStationSim.notify_new_data()


@pytest.mark.parametrize(("case", "kind"), list(cases()))
def test_timeline(simulation, monkeypatch, case, kind):
    robot = Robot(simulation, kind, case[kind])
    monkeypatch.setattr(checks, "_can_status", lambda bus: robot.inputs["can"])
    timeline = case["timeline"]
    ends = [entry["at"] for entry in timeline[1:]] + [timeline[-1]["at"] + LAST_S]
    for entry, end in zip(timeline, ends, strict=True):
        entry = dict(entry)
        began, expect = entry.pop("at"), entry.pop("expect", {})
        robot.apply(entry)
        for loop in range(1, round((end - began) / LOOP_S) + 1):
            robot.loop()
            if loop * LOOP_S >= SETTLED_S - 1e-9:
                when = f"{began + loop * LOOP_S:.2f} s, after the entry at {began} s"
                assert robot.found(expect) == expect, when
