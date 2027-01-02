# Plan

Status: **proposed, 2026-12-31.** Rows marked *proposed* can still change in review.

## Goal

One library that lets any FRC team use raptaboard's robot features, in the way PathPlannerLib and PhotonLib work:
install it, copy an example, and have a page or a checklist working the same day.

## Decisions

| Decision | Choice | |
| --- | --- | --- |
| Name | `raptaboard-lib` for the repo, `raptaboardlib` where dashes don't work | decided |
| Owner | Raptacon | decided |
| Languages | Python, Java, C++ | decided |
| Order | Python (it exists), then Java, then C++ | decided |
| How they share code | they don't: three native libraries, kept the same by shared tests | *proposed* |
| Java package and Maven group | `io.github.raptacon.raptaboard`, `io.github.raptacon` | *proposed* |
| Motors | WPILib Commands v2 first, as a separate part of the library | *proposed* |
| CI | tests on Linux only; macOS and Windows runners just build the C++ release | decided |
| Elastic | everything in ElasticLib, with the same names, defaults and behavior, working with the Elastic dashboard too | decided |
| Mistakes in a page or list | an ordinary error everywhere, also on a robot. Only what fails while running, such as a sensor, is handled there | decided |
| Versions | one number for all three languages, released together | *proposed* |

**Why Java before C++:** in FIRST's
[2026 usage data](https://www.firstinspires.org/community-blog/2026-usage-reporting-data), 3,398 of 3,655 teams used Java
(93.0%), 113 Python (3.1%) and 111 C++ (3.0%). So Java's version of the API has to be the good one, not a translation of Python's.

**Why three native libraries:** a shared C++ core would need Java and Python bindings built for every platform, and most of this
code is callbacks and commands, which cross languages badly. Native Python and Java have nothing to compile. The cost is
making each change three times.

**Why Commands is a separate part:** WPILib doesn't allow Commands v2 and v3 in one project, so the main library can't
need either. Pages, menus and steps with sensors work with no command framework. Commands v3 (Java only) can be added beside v2.

## Layout

```
schemas/       copied from a raptaboard release, with its widget catalog
conformance/   cases that every language runs
python/        the Python package
wpilib/        Java and C++, one Gradle build, from WPILib's vendor template
examples/      python/, java/, cpp/: a starter and a showcase robot in each
docs/          the documentation site (book.toml)
```

## Installing and publishing

| Language | A team does | We publish |
| --- | --- | --- |
| Python | adds `raptaboardlib` to `requires` in `pyproject.toml`, then `python -m robotpy sync` | a pure Python wheel on PyPI |
| Java, C++ | pastes the vendordep's URL in WPILib VS Code (Manage Vendor Libraries) | a vendordep JSON file, and the builds on Maven Central |

- **Maven Central** keeps releases for good and needs no server of ours; DogLog ships its 2027 Java library there. It needs
  a signing key and proof that we own the `io.github.raptacon` name (claimed 2027-01-01). It takes our C++
  builds too, since 0.1.0a4.
  - **Java and C++ go in one upload,** so a version never has only one of them. 0.1.0a3 had only Java.
  - **To try it without publishing:** run the Release workflow by hand, on `main`. Maven Central checks the files, C++ too, and they're taken back. It refuses a version that's
    already published, so set the next one first.
  - Its token and the signing key are secrets of the `maven-central` environment, which the same owners approve. The token can expire.
- **The vendordep file** is on each GitHub release, and the documentation's site has the newest one's.
- **PyPI** through trusted publishing, so there's no password to keep.
  - **To release:** set the version in `python/pyproject.toml` and `wpilib/gradle.properties`, add it to `docs/versions.md`, merge, then push a tag with it, such as `v0.1.0`.
    `.github/workflows/release.yml` tests and builds it, then waits for one of Raptacon's owners to approve it
    (the `pypi` and `maven-central` environments, in the repo's settings, list them).
  - A version can never be uploaded twice, not even after deleting it.
  - **`0.1.0a1`** is an early preview, and keeps the name: PyPI gives a name to whoever uploads first.
- **WPILib's list of vendor libraries** (in VS Code) takes additions case by case, for libraries many teams are likely to use. We
  ask once some do. The URL works without it.
- **A vendordep is for one WPILib version** (`2027.1-1` for the first beta), so each breaking WPILib release needs one of ours, the kickoff release included.

## raptaboard and library versions

raptaboard 0.8.0 ran a checklist only when the robot's format version was exactly the one it knows. With a published
library, updating raptaboard could then stop a team's checklists. Before 0.1:

1. raptaboard accepts a range of formats, and says which side to update when they don't match. *Done in
   [raptaboard #246](https://github.com/tuffinmuffin/raptaboard/pull/246), for 0.8.1.*
2. The library says its name and version on NetworkTables (`/raptaboard/Library`), for raptaboard's problem reports. *Done here; raptaboard reads it from
   the version after 0.8.1.*
3. The documentation has a table of [which versions work together](versions.md). *Done.*

## Tests

1. **Unit tests** in each language.
2. **Same output:** each language builds the same sample, with every kind of widget, key and step. Its pages, checklists and menus have to match
   [`output.json`](https://github.com/Raptacon/raptaboard-lib/blob/main/conformance/output.json). *Python and Java do.*
3. **Same behavior:** timelines in [`conformance/`](https://github.com/Raptacon/raptaboard-lib/tree/main/conformance), played with simulated time. Each has
   inputs (the robot's mode, a button, a sensor, raptaboard) and what has to be true after each one, on every loop until the next. Every motor safety rule
   has at least one. These matter most, as they're what keeps three versions of the motor code equally safe. *Python and Java play them all.*
4. **Against raptaboard:** each showcase robot runs in the simulator without a window (`--nogui --ws-server`, which also takes controller input) while `raptaboard-cli check --address sim`, from a pinned
   raptaboard release, looks for mistakes.

5. **Same as ElasticLib:** what `selectTab` and `sendNotification` publish is compared with ElasticLib's own Java and C++ files, from a pinned
   Elastic release, and a small program written for ElasticLib has to compile with only its import changed. Python is compared with the same
   saved messages until Elastic's file runs on RobotPy 2027.

Later: a raptaboard command that goes through a whole checklist by itself, to test both sides together.

## CI

| When | What |
| --- | --- |
| Pull request | formatting, tests 1 to 5, the examples and the C++ builds for SystemCore and Linux arm64, on Linux, in the containers WPILib vendor libraries use (`wpilib/systemcore-cross-debian`, `wpilib/aarch64-cross-debian`); and the documentation |
| `main` | the same, then the documentation goes to GitHub Pages |
| Weekly | `weekly.yml`: Java and C++ with the newest WPILib release and its development build; Python with the newest RobotPy and raptaboard's `main`. For early warning |
| Tag | build and test C++ on Windows and macOS runners (the only jobs that aren't on Linux); then publish PyPI, Maven and the vendordep, then install each the way a team would and build its starter, on Linux |

**Coverage:** each pull request gets a comment with how many lines and branches each language's tests run, compared with `main`, and a full report
to download. It never fails on a low number: it points at what no test runs, and can't tell whether the rest is checked well.

**Why one system is enough:** the Python and Java libraries are the same files everywhere, so Linux tests what Windows teams run. Only C++
is built for each system:

- **Windows** is what most teams use, and a C++ team can't simulate there without a Windows build. So a release makes one.
- **macOS** gets one too, as other vendors do, so that C++ teams on a Mac can simulate.

Both run the C++ tests in the release's workflow, by hand before a tag too. If something breaks there often, they can join the pull requests' checks.

## Examples

- **Starter:** one page with a graph and a slider, and a checklist with two steps. Short enough to read in a minute.
- **Showcase:** a simulated flywheel and feeder that need no hardware. A page with Stream Deck keys and motor controls, a checklist
  with every kind of step, menus, a notification and controller hints. It's also what the tests run. *Both are written in all three languages.*

robot-2027's `examples/dashboard-test` stays there: it tests raptaboard's widgets, not this library.

## Documentation

An mdBook site, as raptaboard has, on GitHub Pages: install, first page, first checklist, motors and safety, custom checks, and
version tables. Its code comes from the examples, so CI compiles all of it. Each language also gets an API
reference (pdoc, Javadoc, Doxygen). raptaboard's chapter on writing checklists moves here, and its book links to it.

## Order of work

1. **Groundwork**
   - This plan and [the API page](api.md), reviewed.
   - raptaboard: accept a range of formats. *Done.*
   - A tiny Java and C++ build, published and installed in a new project, to prove the Maven setup. *Works from a local folder
     (2026-12-31): new Java and C++ robots, with and without Commands v2, build and run in the simulator. Maven Central is still to try.*
2. **Python 0.1:** the code from robot-2027 (moved, 2026-12-31), the new API (written, 2026-12-31), the shared tests, the examples, PyPI.
   Then robot-2027 uses the package and deletes its copy.
   From the review of the move (#3):
   - Topics go under `/raptaboard/`, not `/Checkout/`, which also held pages and menus. A clean break, in raptaboard 0.8.1. *Done here.*
   - Buttons are given with WPILib's own types: `controller_button(self.driver, Gamepad.Button.FACE_DOWN)`. In Java and C++ too. *Done in Python and Java.*
   - raptaboard puts each widget's starting size in its catalog, so all three languages have the same ones.
3. **Java:** pages, menus and steps with sensors (written, 2027-01-01); motors (written, 2027-01-01); the example robots (written, 2027-01-01); then Maven Central (the release job is written, 2027-01-01; to be tried).
4. **C++:** the same. Pages, menus, steps, motors and the example robots are written (2027-01-01). Next: the release, with a Windows build.
5. **The test toolbox** (written, 2027-01-01): `triggered` and `triggered_and_released` see a sensor change, whichever way round it reads, and [single-purpose parts](toolbox.md) do the
   rest, with the team's own numbers. It's the main thing this library adds beside pages and controls. *To do before 0.1.0:* try the CAN parts on a real SystemCore.
   Later: a list of CAN devices.
6. **Later:** WPILib's vendor list, Commands v3, teams' own checklists run from start to finish in their tests.

| Feature | Python | Java | C++ |
| --- | --- | --- | --- |
| Pages and Stream Deck keys | yes | yes | yes |
| Checklists: people and sensors | yes | yes | yes |
| The test toolbox: filters, guards, wiring tests | yes | yes | yes |
| Menus | yes | yes | yes |
| Motors, from steps and pages | yes | yes | yes |
| Values from functions | yes | yes | yes |
| ElasticLib's notifications and choosing tabs | yes | yes | yes |
| Failing functions don't stop a robot | yes | yes | yes |
| The code's git commit in reports | yes | yes, on a robot with a few lines of `build.gradle` | the same as Java |
