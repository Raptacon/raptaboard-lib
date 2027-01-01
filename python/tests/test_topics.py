"""
Every topic the library uses, in one list, as raptaboard has to have the same ones.

A change here breaks robots and dashboards in use: see "raptaboard and library versions" in docs/plan.md.

Tests written by Claude.
"""

import json
import re
from pathlib import Path

import ntcore
import pytest

import raptaboardlib
from raptaboardlib import Checklist, Page, beam_break, checkbox, controller_button, gauge, menu_add, menu_remove
from raptaboardlib.checkout import Checkout

SENT = {
    "/raptaboard/Format",
    "/raptaboard/Pages/wheel",
    "/raptaboard/PageControls",
    "/raptaboard/Menus/on",
    "/raptaboard/Checklists/Lists/pit",
    "/raptaboard/Checklists/Offer",
    "/raptaboard/Checklists/Step",
    "/raptaboard/Checklists/Readings/pit/beam",
}


@pytest.fixture
def nt():
    """The usual instance, as menus and page controls use no other."""
    instance = ntcore.NetworkTableInstance.get_default()
    instance.start_local()
    yield instance


def test_what_the_library_sends(nt):
    import commands2

    page = Page("wheel", "Wheel")
    page.row(gauge("/Telemetry/speed", 0, 10))
    page.control("Spin", commands2.cmd.idle(commands2.Subsystem()), button=controller_button(0, "face_down"), limit_s=5)
    page.publish()
    menu_add("On", checkbox("/Tunables/on"))
    checklist = Checklist("pit", "Pit")
    checklist.watch("beam", "Block the beam", beam_break(lambda: False))
    checkout = Checkout()
    checkout.add(checklist)
    run = nt.get_string_topic("/raptaboard/Checklists/Run").publish_ex("json", {})
    run.set(json.dumps({"id": "r", "turn": 1, "path": ["pit"], "step": "beam", "open": True}))
    try:
        for _ in range(3):
            checkout.periodic()
            commands2.CommandScheduler.get_instance().run()
        sent = {topic.get_name() for topic in nt.get_topics("/raptaboard/")} - {"/raptaboard/Checklists/Run"}
        assert SENT <= sent
    finally:
        run.close()
        page.withdraw()
        menu_remove("On")


def test_no_other_spelling():
    """NetworkTables tells /Raptaboard/ and /raptaboard/ apart."""
    for file in Path(raptaboardlib.__file__).parent.glob("*.py"):
        roots = set(re.findall(r"[\"`]/(raptaboard|checkout)/", file.read_text(encoding="utf-8"), re.IGNORECASE))
        assert roots <= {"raptaboard"}, file.name
