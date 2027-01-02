"""
What only matters once the library is installed as a package.

Tests written by Claude.
"""

import importlib.metadata
import re
import subprocess
import sys
from pathlib import Path

from wpilib import deployinfo

from raptaboardlib import code_version


def test_the_version_is_the_same_as_javas_and_cpps():
    gradle = (Path(__file__).parents[2] / "wpilib" / "gradle.properties").read_text()
    assert importlib.metadata.version("raptaboardlib") == re.search(r"^libVersion=(.+)$", gradle, re.M)[1]


def test_the_readmes_install_this_version():
    for folder in (Path(__file__).parents[1], Path(__file__).parents[2]):
        versions = re.findall(
            r"raptaboardlib(?:\[\w+\])?==([\w.]+)", (folder / "README.md").read_text(encoding="utf-8")
        )
        assert versions == [importlib.metadata.version("raptaboardlib")], folder


def test_the_examples_use_this_version():
    examples = list((Path(__file__).parents[2] / "examples" / "python").glob("*/pyproject.toml"))
    assert examples
    for example in examples:
        versions = re.findall(r"raptaboardlib(?:\[\w+\])?==([\w.]+)", example.read_text(encoding="utf-8"))
        assert versions == [importlib.metadata.version("raptaboardlib")], example


def test_the_table_of_versions_has_this_one():
    table = (Path(__file__).parents[2] / "docs" / "versions.md").read_text(encoding="utf-8")
    assert f"| {importlib.metadata.version('raptaboardlib')} |" in table


def test_it_needs_no_command_framework():
    """Only steps and buttons that run motors do."""
    code = """
import sys
sys.modules["commands2"] = None
from wpilib import Gamepad
from raptaboardlib import Checklist, Page, Raptaboard, label
page, pit, rb = Page("a", "A"), Checklist("pit", "Pit"), Raptaboard()
page.row(label("Hello"))
page.hint("Drive", Gamepad.Axis.LEFT_Y, controller=0)
pit.confirm("look", "Look", page=page)
rb.add(pit)
rb.update()
"""
    subprocess.run([sys.executable, "-c", code], check=True)


def test_uncommitted_code_is_the_robots_not_the_installed_packages(tmp_path, monkeypatch):
    """On a robot, pip puts this library far from robot.py."""
    (tmp_path / "robot.py").write_text("speed = 1")
    monkeypatch.setattr(code_version, "ROBOT_CODE", tmp_path)
    deployed = {"git-hash": "4a4060312", "git-desc": "4a40603-dirty", "git-branch": "main"}
    monkeypatch.setattr(deployinfo, "get_deploy_data", lambda: deployed)
    code_version.code_version.cache_clear()
    try:
        found = code_version.code_version()
    finally:
        code_version.code_version.cache_clear()
    assert found.edits == code_version.files_hash(tmp_path) != ""
