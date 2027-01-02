# raptaboardlib

Robot code library for [raptaboard](https://github.com/tuffinmuffin/raptaboard), an FRC driver dashboard: pages, Stream Deck
keys, checklists and menus from RobotPy 2027.

**This is an early preview:** it works, but some names will change before 0.1.0. The documentation is at <https://raptacon.github.io/raptaboard-lib/>.

## Install it (Python)

For RobotPy 2027. In your robot project's `pyproject.toml`:

```toml
[tool.robotpy]
requires = ["raptaboardlib[commands]==0.1.0a5"]
```

Then run `python -m robotpy sync` while you're online, and deploy as usual. `[commands]` adds commands2, for steps and buttons that
run motors. Keep the exact version until you have time to update, as names still change.
