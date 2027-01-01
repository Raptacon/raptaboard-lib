"""
``Raptaboard`` itself: values, tabs, messages, what it does every loop, and its examples.

Tests written by Claude.
"""

import doctest
import importlib
import json
import math

import ntcore
import pytest
import telemetry
import wpilib

from raptaboardlib import (
    Checklist,
    ChecklistError,
    Notification,
    NotificationLevel,
    Page,
    PageError,
    Raptaboard,
    elasticlib,
    gauge,
    label,
)

EVERY = ntcore.PubSubOptions(send_all=True, keep_duplicates=True, poll_storage=20)


@pytest.fixture
def rb(nt):
    """One whose NetworkTables WPILib's telemetry uses too, as it does the robot's."""
    telemetry.TelemetryRegistry.reset()
    telemetry.TelemetryRegistry.register_backend("", wpilib.NetworkTablesTelemetryBackend(nt, "/Telemetry"))
    yield Raptaboard(instance=nt, code="")
    telemetry.TelemetryRegistry.reset()


def page(id="one", title="One"):
    made = Page(id, title)
    made.row(label("Hello"))
    return made


@pytest.mark.parametrize("name", ["raptaboardlib", "raptaboardlib.elasticlib", "raptaboardlib.controls"])
def test_examples(name):
    result = doctest.testmod(importlib.import_module(name))
    assert result.attempted > 0
    assert result.failed == 0


class TestPublish:
    def test_a_number_with_a_unit(self, nt, rb):
        speed = [0]
        topic = rb.publish("Shooter/speed", lambda: speed[0], unit="rpm")
        assert topic == "/Telemetry/Shooter/speed"
        assert gauge(topic, 0, 10).title == "speed"
        assert not nt.get_topic(topic).exists(), "nothing before the first update"
        rb.update()
        shown = nt.get_double_topic(topic).subscribe(-1.0)
        assert shown.get() == 0.0
        speed[0] = 2.5
        rb.update()
        assert shown.get() == 2.5, "starting with a whole number doesn't lose the decimals"
        assert nt.get_topic(topic).get_property("unit") == "rpm"

    @pytest.mark.parametrize(
        ("value", "type", "sent"),
        [
            (3, "double", 3.0),
            (True, "boolean", True),
            ("auto", "string", "auto"),
            ([1, 2.5], "double[]", [1.0, 2.5]),
            ((True, False), "boolean[]", [True, False]),
            (["a", "b"], "string[]", ["a", "b"]),
        ],
    )
    def test_what_it_can_send(self, nt, rb, value, type, sent):
        topic = nt.get_topic(rb.publish("x", lambda: value))
        rb.update()
        assert topic.get_type_string() == type
        got = topic.generic_subscribe().get().value()
        assert (list(got) if isinstance(value, (list, tuple)) else got) == sent

    def test_a_wpilib_type(self, nt, rb):
        from wpimath import Pose2d

        topic = nt.get_topic(rb.publish("pose", lambda: Pose2d(1, 2, 0)))
        poses = nt.get_topic(rb.publish("poses", lambda: [Pose2d(1, 2, 0)]))
        rb.update()
        assert (topic.get_type_string(), poses.get_type_string()) == ("struct:Pose2d", "struct:Pose2d[]")

    def test_an_empty_list_waits_for_something_in_it(self, nt, rb):
        values = []
        topic = nt.get_topic(rb.publish("x", lambda: values))
        rb.update()
        assert not topic.exists()
        values.append(1.5)
        rb.update()
        shown = nt.get_double_array_topic("/Telemetry/x").subscribe([9.0])
        assert shown.get() == [1.5]
        values.clear()
        rb.update()
        assert shown.get() == [], "what was there is gone again"

    def test_mistakes(self, rb):
        rb.publish("x", lambda: 1)
        for name, function, says in [
            ("x", lambda: 2, "already a value named 'x'"),
            ("/", lambda: 2, "a name such as"),
            ("/Telemetry/y", lambda: 2, "goes under /Telemetry"),
            ("z", 3.0, "Leave out the brackets"),
        ]:
            with pytest.raises(PageError, match=says):
                rb.publish(name, function)

    def test_one_that_returns_nothing(self, rb):
        rb.publish("x", lambda: None)
        with pytest.raises(TypeError, match="returned nothing") as caught:
            rb.update()
        assert "publish('x'" in caught.value.__notes__[0]


class TestTabsAndMessages:
    def test_elastics_own_calls(self, monkeypatch, nt):
        """One import is all that changes for a robot that has Elastic's file."""
        monkeypatch.setattr(elasticlib, "_usual", elasticlib.Elastic(nt))
        tabs = nt.get_string_topic("/Elastic/SelectedTab").subscribe("", EVERY)
        elasticlib.select_tab("Climb")
        elasticlib.select_tab("Climb")
        elasticlib.select_tab_index(2)
        assert [each.value for each in tabs.read_queue()] == ["Climb", "Climb", "2"]
        messages = nt.get_string_topic("/Elastic/RobotNotifications").subscribe("", EVERY)
        elasticlib.send_notification(
            elasticlib.Notification(
                elasticlib.NotificationLevel.ERROR, "Brownout", "7 V", display_time=500.0, width=400
            )
        )
        # Elastic takes a whole number for the time only, and one with a decimal point for the sizes only.
        assert messages.get() == (
            '{"level": "ERROR", "title": "Brownout", "description": "7 V", '
            '"displayTime": 500, "width": 400.0, "height": -1.0}'
        )

    def test_the_same_from_here(self, nt, rb):
        messages = nt.get_string_topic("/Elastic/RobotNotifications").subscribe("")
        rb.send_notification(Notification(NotificationLevel.WARNING, "Battery low"))
        assert json.loads(messages.get()) == {
            "level": "WARNING",
            "title": "Battery low",
            "description": "",
            "displayTime": 3000,
            "width": 350,
            "height": -1,
        }

    def test_the_stream_decks_tab(self, nt, rb):
        deck = nt.get_string_topic("/raptaboard/Deck/SelectedTab").subscribe("", EVERY)
        rb.select_deck_tab("Deck: One")
        rb.select_deck_tab(1)
        assert [each.value for each in deck.read_queue()] == ["Deck: One", "1"]
        for wrong in (True, None, 1.5):
            with pytest.raises(PageError, match="its name or its number"):
                rb.select_deck_tab(wrong)


class TestPages:
    def test_which_page_is_open(self, nt, rb):
        one = page()
        rb.add(one)
        assert rb.open_page is None
        shown = nt.get_string_topic("/raptaboard/OpenPage").publish()
        shown.set("one")
        assert rb.open_page is one
        shown.set("another robot's")
        assert rb.open_page is None
        shown.set("one")
        rb.remove(one)
        assert rb.open_page is None

    def test_two_with_one_id(self, rb):
        one = page()
        rb.add(one)
        rb.add(one)
        with pytest.raises(PageError, match="already another page"):
            rb.add(page())
        rb.remove(page())
        assert one.published, "not the one that's there"
        rb.remove(one)
        rb.add(page())

    def test_something_else(self, rb):
        with pytest.raises(PageError, match="a Page or a Checklist"):
            rb.add(label("x"))
        with pytest.raises(PageError, match="takes a Page"):
            rb.remove("one")


class TestOnARobot:
    """What fails while it runs, such as a sensor, doesn't stop the robot."""

    def test_a_value_that_comes_and_goes(self, nt, rb, on_a_robot, caplog):
        works, calls = [False], []

        def flaky():
            if not works[0]:
                raise OSError("CAN timeout")
            return 5

        rb.publish("flaky", flaky)
        rb.publish("good", lambda: calls.append(1) or len(calls))
        shown = nt.get_double_topic("/Telemetry/flaky").subscribe(-1.0)
        for _ in range(3):
            works[0] = False
            rb.update()
            assert on_a_robot() == ['Value "flaky" fails: OSError: CAN timeout']
            works[0] = True
            rb.update()
            assert on_a_robot() == []
            assert shown.get() == 5.0
        assert len(calls) == 6, "the others go on"
        said = [record for record in caplog.records if 'Value "flaky" fails' in record.getMessage()]
        assert len(said) == 1, "the Driver Station is told once"

    def test_a_page_that_cant_be_right_is_an_error_there_too(self, rb, on_a_robot):
        with pytest.raises(PageError, match="Did you mean 'max_value'"):
            gauge("/a", 0, 1, max_valeu=1)
        with pytest.raises(PageError, match="add a widget"):
            rb.add(Page("empty", "Empty"))
        assert on_a_robot() == []

    def test_an_error_of_the_librarys_own_turns_off_that_part(self, nt, rb, on_a_robot, monkeypatch):
        """Nobody knows of one. If there is, the robot still drives."""
        calls = []
        monkeypatch.setattr(rb._checklists, "update", lambda: calls.append(1) or 1 / 0)
        value = math.pi
        rb.publish("x", lambda: value)
        rb.update()
        value = 1.0
        rb.update()
        assert calls == [1]
        assert nt.get_double_topic("/Telemetry/x").subscribe(-1.0).get() == 1.0
        assert on_a_robot() == ["Checklists stopped until the robot's code restarts: division by zero"]


def test_offering_one_that_wasnt_added(rb):
    with pytest.raises(ChecklistError, match="Add the checklist"):
        rb.offer(Checklist("x", "X"))
