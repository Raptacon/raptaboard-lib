# raptaboard-lib

Robot code library for [raptaboard](https://github.com/tuffinmuffin/raptaboard), an FRC driver dashboard.
From Python, Java or C++, a robot can send raptaboard:

- **Pages:** dashboard tabs and Stream Deck keys, with sliders, graphs and buttons that run motors for a test.
- **Checklists:** step-by-step robot checks for the pit, where the robot checks its own sensors.
- **Menus and messages:** the auto to run, which code is on the robot, and notifications.

**Status: planning.** There's nothing to install yet. The Python library is in `python/`, moved from
[robot-2027](https://github.com/Raptacon/robot-2027). Its API still changes before 0.1. Java and C++ have only their build so far.

Documentation: <https://raptacon.github.io/raptaboard-lib/>

- [The plan](docs/plan.md): what gets built, in which order, and how it's tested and published.
- [The API](docs/api.md): the same robot in all three languages.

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
