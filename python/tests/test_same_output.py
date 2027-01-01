"""
Builds the sample that every language builds, and compares it with ``conformance/output.json``. Java's is
``wpilib/src/test/java/io/github/raptacon/raptaboard/SameOutputTest.java``: change both together, and then write the
file again with ``UPDATE_OUTPUT=1 python -m pytest tests/test_same_output.py``.

Tests written by Claude.
"""

import json
import os
from pathlib import Path

import commands2
import ntcore
from wpilib import Gamepad

from raptaboardlib import (
    Checklist,
    Page,
    Raptaboard,
    beam_break,
    camera,
    checkbox,
    choices,
    chooser,
    command,
    controller_button,
    field,
    gauge,
    graph,
    heading,
    hold_key,
    info,
    label,
    light,
    line,
    moved,
    number,
    pid,
    pressed,
    seen,
    set_key,
    slider,
    step,
    switch,
    table,
    text,
    toggle_button,
    toggle_key,
    widget,
    within,
)

FILE = Path(__file__).parents[2] / "conformance" / "output.json"
SETPOINT = "/Tunables/Flywheel/setpoint"
SPEED = "/Telemetry/Flywheel/speed"


def widgets_page():
    page = Page("widgets", "Every widget")
    page.row(
        graph(SPEED, line(SETPOINT, "Wanted", "#FF8800"), line("/a/b"), title="Speed", size=(6, 3), time_displayed=10.0)
    )
    page.row(graph(SPEED), gauge(SPEED, 0, 6000), slider(SETPOINT, 0, 6000, step=50))
    page.row(label("Hands clear", background_color="#224466"), text("/Telemetry/mode"), number("/a/count", 0))
    page.row(number("/a/angle", 1, "rad", "deg"), number("/a/volts", 2, "V", title="Battery"))
    page.row(light("/a/on"), switch("/a/on"), toggle_button("/a/on"), heading("/a/yaw"), text("/a/selected/tune"))
    page.row(table("/a/offsets"), table("/a/poses", "struct:Pose2d[]"), pid("/Tunables/pid"), command("/Tunables/run"))
    page.row(camera("Front Camera"), field("/Telemetry/pose"), widget("Alerts", "/Telemetry/Alerts"))
    page.row(widget("SwerveDrive", "/a/drive"), widget("Mechanism2d", "/a/arm"), widget("Driver Station", "/a/ds"))
    page.row(widget("Battery", "/Telemetry/volts", low_below=11.0), light("/a/far", at=(20, 1.5)))
    return page


def keys_page():
    page = Page("keys", "Keys and hints")
    page.row(label("Keys"))
    page.deck(
        choices(SETPOINT, {"Slow": 1000, "Fast": 4000}),
        step(SETPOINT, 100, 0, 6000),
        step(SETPOINT, -0.5),
        set_key("/a/go", True, "Go"),
        toggle_key("/a/on"),
        gauge(SPEED, 0, 6000, optional=True),
        gauge(SPEED, 0, 6000, size=(2, 2), optional=True),
    )
    page.deck_for("neo", hold_key("/a/hold", at=(1, 1)), label("First"))
    page.hint("Run the intake", Gamepad.Button.FACE_RIGHT, controller=1, name="mechanisms", how="hold")
    page.hint("Drive", Gamepad.Axis.LEFT_Y, controller=0)
    page.hint("Shoot", Gamepad.Axis.RIGHT_TRIGGER, controller=0, label="R2")
    return page


def controls_page(roller):
    page = Page("controls", "Controls and a hint")
    page.row(label("Hands clear"))
    page.hint("Lights", Gamepad.Button.FACE_UP, controller=0)
    a, b = Gamepad.Button.FACE_DOWN, Gamepad.Button.DPAD_LEFT
    page.control("In", roller.run(lambda: None), button=controller_button(0, a), limit_s=2.5)
    other = controller_button(1, b, label="Left", name="driver")
    page.control("Out", roller.run(lambda: None), button=other, limit_s=60, toggle=True)
    page.idle(roller.run(lambda: None))
    return page


def lists(page, roller):
    feeder = Checklist("feeder", "Feeder", when="repair", text="On blocks.", skip_reasons=["Feeder is off"])
    feeder.watch("beam", "Block the beam", beam_break(lambda: False), ask="Does it show broken?", limit_s=30)
    feeder.watch("switch", "Press the switch", pressed(lambda: False), "The lower one.", acknowledge=False)
    feeder.watch("turn", "Turn the wheel", moved(lambda: 0.0, at_least=1, unit="turns"), page=page)
    feeder.watch(
        "volts", "Battery", within(lambda: 0.0, 12.5, tolerance=0.5), widgets=[graph("/a/volts")], limit_s=60.5
    )
    feeder.watch("camera", "Plug it in", seen(lambda: False), ask="Is it sharp?", verdict="operator", widgets=[])

    spin = controller_button(0, Gamepad.Button.RIGHT_BUMPER)
    check = within(lambda: 0.0, 2000, tolerance=50, unit="rpm")
    feeder.run("spin", "Spin it", roller.run(lambda: None), button=spin, limit_s=5, check=check)
    feeder.run(
        "look", "Watch it", roller.run(lambda: None), button=spin, limit_s=20, toggle=True, ask="Is it straight?"
    )

    after = Checklist("after-match", "After a match", when="match", version="3", page=page)
    after.confirm("look", "Nothing loose", "Walk round it.", live=["/a/b"], skip_reasons=["Too dark"])
    after.confirm("graph", "Look at it", widgets=[graph("/a/b", time_displayed=5.0), light("/a/on")])
    after.enter("battery", "Battery's voltage", unit="V", low=0, high=15)
    after.enter("tires", "Wear", choices=["Good", "Worn"])
    after.enter("notes", "Notes", words=True)
    after.sublist(feeder, skip_reasons=["Not now"])
    return after


def test_the_sample_is_the_same_in_every_language(nt):
    everything = ntcore.MultiSubscriber(nt, ["/raptaboard/"])
    rb = Raptaboard(instance=nt, code="main @ 4a40603")
    roller = commands2.Subsystem()
    page = widgets_page()
    rb.add(page)
    rb.add(keys_page())
    rb.add(controls_page(roller))
    rb.add(lists(page, roller))
    rb.menu("Auto mode", chooser("/Tunables/Auto/"), hint="What autonomous runs")
    rb.menu("Slow", checkbox("/Tunables/Slow"))
    rb.menu("Code", info("/Telemetry/Code/version"), row=1, warn=True)
    sent = {
        name: json.loads(nt.get_entry(name).get_string(""))
        for name in sorted(topic.get_name() for topic in nt.get_topics())
        if name.startswith(("/raptaboard/Pages/", "/raptaboard/Checklists/Lists/", "/raptaboard/Menus/"))
    }
    everything.close()
    commands2.CommandScheduler.reset_instance()
    if os.environ.get("UPDATE_OUTPUT"):
        FILE.write_text(json.dumps(sent, indent=1, ensure_ascii=False) + "\n", encoding="utf-8")
    assert sent == json.loads(FILE.read_text(encoding="utf-8"))
