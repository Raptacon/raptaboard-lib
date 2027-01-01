"""
What several test files use.

Tests written by Claude.
"""

import gc

import ntcore
import pytest
import wpilib
from wpilib.simulation import AlertSim


@pytest.fixture
def nt():
    """NetworkTables of the test's own, with nothing on the network."""
    instance = ntcore.NetworkTableInstance.create()
    instance.start_local()
    yield instance
    instance.stop_local()
    # Before its number is used again: what's thrown away later would close the next one's topics.
    gc.collect()
    ntcore.NetworkTableInstance.destroy(instance)


@pytest.fixture
def on_a_robot(monkeypatch):
    """The library believes it's on a real robot. Gives a function for the alerts that are up."""
    monkeypatch.setattr(wpilib.RobotBase, "is_real", staticmethod(lambda: True))
    AlertSim.reset_data()
    yield lambda: [alert.text for alert in AlertSim.get_active()]
    AlertSim.reset_data()
