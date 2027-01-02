# raptaboard-lib

Robot code library for [raptaboard](https://tuffinmuffin.github.io/raptaboard/), an FRC driver dashboard.
From Python, Java or C++, a robot can send raptaboard pages, checklists, menus and messages.

**Status: early preview.** Python is on [PyPI](https://pypi.org/project/raptaboardlib/), and Java and C++ are on Maven Central. Some names will still change before
0.1.0, so use the newest preview.

- [Write a first checklist](https://tuffinmuffin.github.io/raptaboard/guide/writing-checklists.html) in Python, in raptaboard's book.
- [The API](api.md): the same robot in all three languages.
- [Example robots](https://github.com/Raptacon/raptaboard-lib/tree/main/examples): a small one to start from, and one with everything.
- [The plan](plan.md): what gets built, in which order, and how it's tested and published.
- [Java reference](java/index.html): what the Java library has so far, made from its source.

## Install it

You need raptaboard 0.8.1 or newer, and WPILib or RobotPy 2027. raptaboard can be newer than the library: if the two ever don't fit, it says which one to update.

**Python:** in your robot project's `pyproject.toml`, or in the `requires` list that's there already:

```toml
[tool.robotpy]
requires = ["raptaboardlib[commands]==0.1.0a5"]
```

Then run `python -m robotpy sync` while you're online, and deploy as usual. `[commands]` adds commands2, for steps and buttons that run motors. Keep the exact
version until you have time to update, as names still change.

**Java and C++:** in WPILib VS Code, choose **Manage Vendor Libraries**, then **Install new libraries (online)**, and paste:

```
https://raptacon.github.io/raptaboard-lib/RaptaboardLib.json
```

Then build once while you're online. **Check for updates (online)** in the same menu gets a newer version.

The library is for WPILib and RobotPy 2027. It's made by FRC Team 3200, Raptacon, under the
[MIT license](https://github.com/Raptacon/raptaboard-lib/blob/main/LICENSE).
