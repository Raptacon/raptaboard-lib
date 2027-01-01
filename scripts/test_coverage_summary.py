"""
The coverage report (``coverage_summary.py``).

Tests written by Claude.
"""

import datetime
import json
import tempfile
import unittest
from pathlib import Path

import coverage_summary

JAVA = """<?xml version="1.0"?><!DOCTYPE report PUBLIC "-//JACOCO//DTD Report 1.1//EN" "report.dtd">
<report name="x"><package name="io/rb"><class name="io/rb/A"><counter type="LINE" missed="9" covered="9"/></class>
<sourcefile name="A.java"><line nr="1"/><counter type="BRANCH" missed="1" covered="3"/>
<counter type="LINE" missed="5" covered="15"/></sourcefile><sourcefile name="None.java"/></package></report>"""

CPP = json.dumps(
    {
        "files": [
            {
                "filename": "src/main/native/cpp/A.cpp",
                "line_covered": 7,
                "line_total": 10,
                "branch_covered": 1,
                "branch_total": 4,
            }
        ]
    }
)


def python(covered):
    summary = {"covered_lines": covered, "num_statements": 10, "covered_branches": 1, "num_branches": 2}
    return json.dumps({"files": {"raptaboardlib/a.py": {"summary": summary}}})


class Report(unittest.TestCase):
    def setUp(self):
        folder = tempfile.TemporaryDirectory()
        self.addCleanup(folder.cleanup)
        self.now, self.main = Path(folder.name, "now"), Path(folder.name, "main")
        for each in (self.now, self.main):
            each.mkdir()
        (self.now / "python.json").write_text(python(9))
        (self.now / "java.xml").write_text(JAVA)
        (self.now / "cpp.json").write_text(CPP)

    def report(self):
        when = datetime.datetime(2027, 1, 9, 12, 0)
        return coverage_summary.report(coverage_summary.read(self.now), coverage_summary.read(self.main), when)

    def test_every_language_against_main(self):
        (self.main / "python.json").write_text(python(8))
        text = self.report()
        self.assertTrue(text.startswith(coverage_summary.MARKER))
        self.assertIn("| Python | 90.0% (9/10) | 50.0% (1/2) | +10.0 |", text)
        self.assertIn("| Java | 75.0% (15/20) | 75.0% (3/4) | new |", text)
        self.assertIn("| C++ | 70.0% (7/10) | 25.0% (1/4) | new |", text)
        self.assertIn("| `cpp/A.cpp` |", text)
        self.assertLess(text.index("`io/rb/A.java`"), text.index("`raptaboardlib/a.py`"), "the least covered first")
        self.assertNotIn("None.java", text)

    def test_with_nothing_from_main(self):
        self.assertIn("| Python | 90.0% (9/10) | 50.0% (1/2) | new |", self.report())


if __name__ == "__main__":
    unittest.main()
