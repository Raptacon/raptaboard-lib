"""
The robot in docs/api.md runs: its Python is taken from the page, so it can't fall behind the code.

Tests written by Claude.
"""

import re
import subprocess
import sys
from pathlib import Path

ROBOT = """
import commands2


class Shooter(commands2.Subsystem):
    def speed(self):
        return 1500

    def follow_setpoint(self):
        return self.run(lambda: None)

    def spin_at(self, speed):
        return self.run(lambda: None)


class Feeder(commands2.Subsystem):
    def blocked(self):
        return False

"""

USE = """
import json
import ntcore

nt = ntcore.NetworkTableInstance.get_default()
robot = Robot()
robot.robot_periodic()


def sent(topic):
    return json.loads(nt.get_string_topic("/raptaboard/" + topic).subscribe("null").get())


assert nt.get_double_topic("/Telemetry/Shooter/speed").subscribe(0.0).get() == 1500.0
assert sent("Pages/flywheel")["controls"][0]["title"] == "Spin at the setpoint"
steps = sent("Checklists/Lists/after-match")["steps"]
assert [step["kind"] for step in steps] == ["confirm", "enter", "watch", "run"]
assert sent("Menus/auto")["kind"] == "choices"
print("It runs")
"""


def test_the_robot_in_the_api_page(tmp_path):
    page = (Path(__file__).parents[2] / "docs" / "api.md").read_text(encoding="utf-8")
    (example,) = (code for code in re.findall(r"```python\n(.*?)```", page, re.S) if "class Robot" in code)
    (tmp_path / "robot.py").write_text(ROBOT + example + USE)
    done = subprocess.run([sys.executable, "robot.py"], cwd=tmp_path, capture_output=True, text=True, timeout=60)
    assert "It runs" in done.stdout, done.stderr
