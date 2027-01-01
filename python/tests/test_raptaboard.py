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
    info,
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
    """Whatever works keeps working, and what was left out is never silent."""

    @pytest.fixture(autouse=True)
    def _robot(self, on_a_robot):
        self.alerts = on_a_robot

    def test_a_misspelled_setting_leaves_out_its_page_only(self, nt, rb, caplog):
        bad = Page("flywheel", "Flywheel")
        bad.row(label("Fine"), gauge("/Telemetry/rpm", 0, 6000, max_valeu=1))
        bad.row(label("After it"))
        rb.add(bad)
        rb.add(page())
        assert not nt.get_topic("/raptaboard/Pages/flywheel").exists()
        assert nt.get_topic("/raptaboard/Pages/one").exists()
        says = "Page \"Flywheel\" left out: Radial Gauge has no setting 'max_valeu'. Did you mean 'max_value'?"
        assert self.alerts() == [says]
        line = TestOnARobot.test_a_misspelled_setting_leaves_out_its_page_only.__code__.co_firstlineno + 2
        assert f"{says} (test_raptaboard.py:{line})" in caplog.text
        rb.select_tab(bad)
        rb.remove(bad)
        rb.update()
        assert len(self.alerts()) == 1, "the page's users say nothing more"

    @pytest.mark.parametrize(
        "make",
        [
            lambda: Page("Bad id", "Bad"),
            lambda: Page("bad"),
            lambda: Page.from_file("gone.json", "bad"),
            lambda: Page("bad", "Bad"),
            lambda: Checklist("Bad id", "Bad"),
            lambda: Checklist("bad", "Bad", wen="match"),
            lambda: Checklist("bad", "Bad"),
        ],
    )
    def test_ones_that_cant_be_made(self, rb, make):
        made = make()
        rb.add(made)
        rb.add(made)
        (alert,) = self.alerts()
        assert "left out" in alert
        rb.update()

    def test_using_what_couldnt_be_made_does_no_harm(self, rb):
        bad = Checklist("Bad id", "Bad")
        bad.confirm("a", "A")
        bad.sublist(Checklist("fine", "Fine"))
        rb.offer(bad)
        broken = gauge("no slash", 0, 1)
        assert not broken.settings.get("x")
        worse = Page("Bad id", "Bad")
        worse.row(broken)
        worse.deck([broken])
        worse.hint("X", "face_up", controller=0)
        assert worse.published is False

    def test_deck_keys_from_a_generator(self, rb):
        bad = page()
        bad.deck(label(name, colour="#FFFFFF") for name in ("a", "b"))
        rb.add(bad)
        assert "no setting 'colour'" in self.alerts()[0]

    def test_a_list_with_a_mistake_anywhere_is_left_out_whole(self, nt, rb):
        inner = Checklist("inner", "Inner")
        inner.confirm("a", "A")
        outer = Checklist("outer", "Outer")
        outer.sublist(inner)
        inner.confirm("a", "The same id")
        rb.add(outer)
        assert not nt.get_topic("/raptaboard/Checklists/Lists/outer").exists()
        assert not nt.get_topic("/raptaboard/Checklists/Lists/inner").exists()
        assert "already has a step with that id" in self.alerts()[0]

    def test_a_steps_widgets(self, rb):
        bad = Checklist("bad", "Bad")
        bad.confirm("a", "A", widgets=(gauge(topic, 0, 1) for topic in ("/a", "b")))
        rb.add(bad)
        assert "must be a full path" in self.alerts()[0]

    def test_a_page_that_goes_wrong_later_stays_as_it_was(self, nt, rb):
        one = page()
        rb.add(one)
        before = nt.get_string_topic("/raptaboard/Pages/one").subscribe("")
        was = before.get()
        one.row(gauge("bad", 0, 1))
        rb.add(one)
        assert before.get() == was
        assert self.alerts()[0].startswith('Page "One" not changed: ')

    def test_menus(self, nt, rb):
        rb.menu("Code", info("no slash"))
        assert self.alerts()[0].startswith('Menu "Code" left out: ')
        rb.menu("Code", info("/Telemetry/Code"))
        assert self.alerts() == []
        assert nt.get_topic("/raptaboard/Menus/code").exists()
        rb.menu("Code")
        assert "menu(...) did nothing" in self.alerts()[0]

    def test_a_value_that_stops(self, nt, rb):
        calls = []

        def bad():
            calls.append(1)
            return 1 / (2 - len(calls))

        rb.publish("bad", bad)
        rb.publish("good", lambda: len(calls))
        rb.publish("good", lambda: 0)
        assert rb.publish("not a function", 3) == "/Telemetry/not a function"
        for _ in range(4):
            rb.update()
        assert len(calls) == 2, "not called again"
        assert nt.get_double_topic("/Telemetry/good").subscribe(-1.0).get() == 2.0
        assert 'Value "bad" stopped: ZeroDivisionError: division by zero' in self.alerts()
        assert len(self.alerts()) == 3

    def test_an_error_of_the_librarys_own_turns_off_that_part(self, nt, rb, monkeypatch):
        """Nobody knows of one. If there is, the robot still drives."""
        calls = []
        monkeypatch.setattr(rb._checkout, "update", lambda: calls.append(1) or 1 / 0)
        value = math.pi
        rb.publish("x", lambda: value)
        rb.update()
        value = 1.0
        rb.update()
        assert calls == [1]
        assert nt.get_double_topic("/Telemetry/x").subscribe(-1.0).get() == 1.0
        assert self.alerts() == ["Checklists stopped until the robot's code restarts: division by zero"]


def test_offering_one_that_wasnt_added(rb):
    with pytest.raises(ChecklistError, match="Add the checklist"):
        rb.offer(Checklist("x", "X"))
