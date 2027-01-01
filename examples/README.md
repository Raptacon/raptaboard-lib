# Example robots

None of them needs hardware: they run in WPILib's simulator.

| | |
| --- | --- |
| [`python/starter`](python/starter/robot.py) | one page with a graph and a slider, and a checklist with two steps. Start here |
| [`python/showcase`](python/showcase/robot.py) | one of everything: a page with Stream Deck keys and a motor button, checklists with every kind of step, menus and a message |

To try one, with RobotPy 2027 installed:

```
cd python/starter
python -m robotpy sync
python -m robotpy sim
```

Then connect raptaboard to the simulator, and turn on **Robot pages**.

CI plays a whole session with the showcase ([`scripts/play_showcase.py`](../scripts/play_showcase.py)): it enables the robot, holds the controller's button, and
checks that the flywheel turns only when it may.
