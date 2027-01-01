# CLAUDE.md

Guidance for Claude Code working in this repo.

raptaboard-lib is the robot side of [raptaboard](https://github.com/tuffinmuffin/raptaboard): pages, checklists,
menus and motor controls from Python, Java and C++. Read `docs/plan.md` (decisions, order of work) and
`docs/api.md` (the API) first.

- **raptaboard owns the format.** Its `docs/checklists.md` and `schemas/robot/` say what goes over NetworkTables.
  The copies here are never edited by hand.
- **Three native libraries, one behavior.** A change to one language comes with its case in `conformance/`, and an entry in
  `docs/plan.md`'s feature table if the others don't have it yet.
- **ElasticLib's names, defaults and behavior stay as they are** (`docs/api.md`, "Coming from Elastic"). Add beside them, don't rename.
- **Motor safety rules aren't options:** enabled in Utility mode, no FMS, a controller button read by the robot, a
  time limit. See "Safety" in raptaboard's `docs/checklists.md`.
- **Newest WPILib and RobotPy only.** No code for older versions.
- **CI runs on Linux.** No macOS runners. Windows only to build C++ for a release.
- **Before pushing:** `cd wpilib && ./gradlew build publish` (JDK 25), and `mdbook build` after a change in `docs/`. C++ tests: look for
  the count in the output, as WPILib's test `main` also passes with none.
- **Python before pushing:** in `python/`, `pip install --pre -e ".[commands]" --group dev` once, then `ruff check .`, `ruff format --check .` and
  `python -m pytest`. Ruff takes `../examples ../scripts` too, with `--config pyproject.toml`.
- **The showcase robots** have to get through `scripts/play_showcase.py`, which its first lines explain. It needs NetworkTables' port 5810.
- **The Java and C++ example robots** use the library from `wpilib/build/repos`: `./gradlew publish` there first. A Mac has to add `osxuniversal` to run the C++ ones (examples/README.md): don't commit that. Their `vendordeps/RaptaboardLib.json` is a copy of the one it makes.
- **Coverage:** CI comments on each pull request (`scripts/coverage_summary.py`). In `python/`: `python -m pytest --cov --cov-report=html`. Java: `./gradlew jacocoTestReport`. C++ is only measured in CI: `-Pcoverage` and gcovr, on Linux.
- Few pull requests: put small related changes in one, as separate commits.
- Mark tests written by Claude with a comment saying so.
