# Example robots

None of them needs hardware: they run in WPILib's simulator.

| | |
| --- | --- |
| Starter: [Python](python/starter/robot.py), [Java](java/starter/src/main/java/first/robot/Robot.java), [C++](cpp/starter/src/main/cpp/Robot.cpp) | one page with a graph and a slider, and a checklist with two steps. Start here |
| Showcase: [Python](python/showcase/robot.py), [Java](java/showcase/src/main/java/first/robot/Robot.java), [C++](cpp/showcase/src/main/cpp/Robot.cpp) | one of everything: a page with Stream Deck keys and a motor button, checklists with every kind of step, menus and a message |

To try one, with RobotPy 2027 installed:

```
cd python/starter
python -m robotpy sync
python -m robotpy sim
```

The Java and C++ ones use this repository's own build of the library, so build it first. That needs a JDK 25 and a C++ compiler:

```
cd wpilib
./gradlew publish
cd ../examples/java/starter
./gradlew run
```

For C++ it's `cd ../examples/cpp/starter`, then `./gradlew simulateNative`. On a Mac, first add `"osxuniversal"` to `binaryPlatforms` in the robot's
`vendordeps/RaptaboardLib.json`: releases have no C++ library for a Mac, but your own build does.

Then connect raptaboard to the simulator, and turn on **Robot pages**.

**The git commit in reports:** the `build.gradle` files of the Java and C++ robots have a block that saves the branch, commit and uncommitted changes in the robot's program.
Copy it to your own `build.gradle` to see in a checklist's report which code the robot had. Nothing needs it.

CI plays a whole session with each showcase ([`scripts/play_showcase.py`](../scripts/play_showcase.py)): it enables the robot, holds the controller's button, and
checks that the flywheel turns only when it may.
