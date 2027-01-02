# raptaboard-lib

Robot code library for [raptaboard](https://github.com/tuffinmuffin/raptaboard), an FRC driver dashboard.
From Python, Java or C++, a robot can send raptaboard:

- **Pages:** dashboard tabs and Stream Deck keys, with sliders, graphs and buttons that run motors for a test.
- **Checklists:** step-by-step robot checks for the pit, where the robot checks its own sensors.
- **Menus and messages:** the auto to run, which code is on the robot, and notifications.

**Status: early preview.** Python works and is on [PyPI](https://pypi.org/project/raptaboardlib/), but some names will change before 0.1.0.
Java is on Maven Central from 0.1.0a3, and C++ from 0.1.0a4.

Documentation: <https://raptacon.github.io/raptaboard-lib/>

- [The plan](docs/plan.md): what gets built, in which order, and how it's tested and published.
- [The API](docs/api.md): the same robot in all three languages.
- [Example robots](examples/README.md): a small one to start from, and one with everything.

## Install it (Python)

For RobotPy 2027. In your robot project's `pyproject.toml`:

```toml
[tool.robotpy]
requires = ["raptaboardlib[commands]==0.1.0a5"]
```

Then run `python -m robotpy sync` while you're online, and deploy as usual. `[commands]` adds commands2, for steps and buttons that
run motors. Keep the exact version until you have time to update, as names still change.

## Install it (Java and C++)

For WPILib 2027. In WPILib VS Code, choose **Manage Vendor Libraries**, then **Install new libraries (online)**, and paste:

```
https://raptacon.github.io/raptaboard-lib/RaptaboardLib.json
```

Then build once while you're online. The [Java starter](examples/java/starter) and the [C++ starter](examples/cpp/starter) are small robots to copy from.

The C++ library is for SystemCore, and for simulating on Windows, macOS and Linux (x86-64, and arm64 too). Include `<raptaboard/Raptaboard.hpp>`, and
`<raptaboard/CommandsV2.hpp>` for motors.

## First steps

raptaboard's book shows how to [write a first checklist](https://tuffinmuffin.github.io/raptaboard/guide/writing-checklists.html), in Python. [The API](docs/api.md) has the same robot in Java and C++.

## Building it

Java and C++ need a JDK 25 and a C++ compiler; Gradle downloads WPILib:

```
cd wpilib
./gradlew build publish
```

That runs the tests and puts the library and its vendordep in `wpilib/build/repos`.

Python is in `python/`: `pip install --pre -e ".[commands]" --group dev`, then `python -m pytest`.
`mdbook serve` shows the documentation.

Made by FRC Team 3200, Raptacon. [MIT license](LICENSE); [third-party notices](THIRD-PARTY-NOTICES.md).
