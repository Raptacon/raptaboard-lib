# Which versions work together

| This library | raptaboard | WPILib (Java and C++) | RobotPy |
| --- | --- | --- | --- |
| 0.1.0a5 | 0.8.1 or newer | 2027.1-1 | 2027.1.0b1 or newer |
| 0.1.0a4 | 0.8.1 or newer | 2027.1-1 | 2027.1.0b1 or newer |
| 0.1.0a3 | 0.8.1 or newer | 2027.1-1 (Java only) | 2027.1.0b1 or newer |
| 0.1.0a1, 0.1.0a2 | 0.8.1 or newer | | 2027.1.0b1 or newer |

- **raptaboard can be newer than the library.** It keeps running the checklists of older libraries, at least until the season is over, so a robot's code can stay
  as it is while raptaboard updates. If the two ever don't fit, raptaboard says which one to update.
- **raptaboard 0.8.0 doesn't work** with any of these. It looks for a robot's checklists, pages and menus under other names.
- **WPILib 2027.1-1** is every version that starts with that, such as 2027.1-1.1-beta. When the number after the dash changes, a team's code has to be built again,
  so Java and C++ need a new version of this library too. The kickoff release may be one.
- **A RobotPy newer than the one in the table** usually works, but it can change names until its betas are over. If something breaks, tell us.

Each week, this library is also tested with the newest WPILib and RobotPy, and with what raptaboard will release next.
