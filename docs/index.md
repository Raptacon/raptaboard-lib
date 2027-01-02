# raptaboard-lib

Robot code library for [raptaboard](https://tuffinmuffin.github.io/raptaboard/), an FRC driver dashboard.
From Python, Java or C++, a robot can send raptaboard pages, checklists, menus and messages.

**Status: early preview.** Python works and is on [PyPI](https://pypi.org/project/raptaboardlib/), but some names will change before 0.1.0.
Java is on Maven Central from 0.1.0a3, and C++ from 0.1.0a4.

- [Install it](https://tuffinmuffin.github.io/raptaboard/guide/robot-library.html#install-it) and
  [write a first checklist](https://tuffinmuffin.github.io/raptaboard/guide/writing-checklists.html) in Python, in raptaboard's book.
- **Install it in Java or C++:** in WPILib VS Code, choose **Manage Vendor Libraries**, then **Install new libraries (online)**, and paste
  `https://raptacon.github.io/raptaboard-lib/RaptaboardLib.json`.
- [Which versions work together](versions.md): this library, raptaboard, and WPILib or RobotPy.
- [The API](api.md): the same robot in all three languages.
- [Example robots](https://github.com/Raptacon/raptaboard-lib/tree/main/examples): a small one to start from, and one with everything.
- [The plan](plan.md): what gets built, in which order, and how it's tested and published.
- [Java reference](java/index.html): what the Java library has so far, made from its source.

The library is for WPILib and RobotPy 2027. It's made by FRC Team 3200, Raptacon, under the
[MIT license](https://github.com/Raptacon/raptaboard-lib/blob/main/LICENSE).
