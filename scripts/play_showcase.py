#!/usr/bin/env python3
"""Play a whole session with a showcase robot, as the person with the controller and as raptaboard, and check what it does.

Usage: python3 scripts/play_showcase.py [--port 5810] [--check <raptaboard-cli>] -- <command that starts the robot>

The robot has to run in WPILib's simulator with its WebSocket server and no window, such as:

  cd examples/python/showcase
  python ../../../scripts/play_showcase.py -- python -m robotpy sim --nogui --ws-server

  cd examples/java/showcase
  python ../../../scripts/play_showcase.py -- ./gradlew run -Pheadless

  cd examples/cpp/showcase
  python ../../../scripts/play_showcase.py -- ./gradlew simulateNative -Pheadless

The Driver Station, the controller and the sensor go through the WebSocket, and raptaboard's part through NetworkTables. So
it works for a robot in any language. With --check, raptaboard's own tool looks the robot over as well.

Written by Claude.
"""

import argparse
import base64
import json
import os
import signal
import socket
import struct
import subprocess
import sys
import tempfile
import threading
import time

import ntcore

WEBSOCKET = ("127.0.0.1", 3300)
PATIENCE_S = 10.0
"""The longest wait for anything."""
MODES = {"auto": 1, "teleop": 2, "utility": 3}


class Simulator:
    """The Driver Station, a controller and a sensor, over the simulator's WebSocket."""

    def __init__(self, robot: subprocess.Popen) -> None:
        end = time.monotonic() + 30
        while True:
            try:
                self._socket = socket.create_connection(WEBSOCKET, 1)
                break
            except OSError:
                if time.monotonic() > end or robot.poll() is not None:
                    raise SystemExit("The simulator's WebSocket server didn't start.") from None
                time.sleep(0.1)
        key = base64.b64encode(os.urandom(16)).decode()
        self._socket.sendall(
            f"GET /wpilibws HTTP/1.1\r\nHost: localhost:{WEBSOCKET[1]}\r\nUpgrade: websocket\r\nConnection: Upgrade\r\n"
            f"Sec-WebSocket-Key: {key}\r\nSec-WebSocket-Version: 13\r\n\r\n".encode()
        )
        self._socket.settimeout(None)
        self.station = {">ds": True, ">enabled": False, ">robotMode": MODES["teleop"]}
        self.a = self.bumper = self.blocked = False
        threading.Thread(target=self._read, daemon=True).start()
        threading.Thread(target=self._write, daemon=True).start()

    def _read(self) -> None:
        # What the simulator says isn't needed, but it stops if nobody takes it.
        try:
            while self._socket.recv(65536):
                pass
        except OSError:
            pass

    def _write(self) -> None:
        try:
            while True:
                buttons = [False] * 15
                # A and the right bumper, as SDL numbers them.
                buttons[0], buttons[10] = self.a, self.bumper
                pad = {">axes": [0.0] * 6, ">buttons": buttons, ">povs": [0]}
                self._send("Joystick", "0", pad)
                self._send("DIO", "0", {"<>value": not self.blocked})
                self._send("DriverStation", "", self.station | {">new_data": True})
                time.sleep(0.02)
        except OSError:
            pass  # The robot has stopped.

    def _send(self, type: str, device: str, data: dict) -> None:
        text = json.dumps({"type": type, "device": device, "data": data}).encode()
        size = bytes([0x80 | len(text)]) if len(text) < 126 else bytes([0xFE]) + struct.pack(">H", len(text))
        # A client has to mask what it sends. With zeros it stays as it is.
        self._socket.sendall(b"\x81" + size + bytes(4) + text)

    def mode(self, name: str, *, enabled: bool) -> None:
        self.station = {">ds": True, ">enabled": enabled, ">robotMode": MODES[name]}


class Dashboard:
    """raptaboard's part."""

    def __init__(self, port: int) -> None:
        self.nt = ntcore.NetworkTableInstance.create()
        self.nt.start_client("showcase-test")
        self.nt.set_server("127.0.0.1", port)
        every = ntcore.PubSubOptions(send_all=True)
        self._open = self.nt.get_string_topic("/raptaboard/OpenPage").publish(every)
        self._run = self.nt.get_string_topic("/raptaboard/Checklists/Run").publish_ex("json", {}, every)
        self._subscribers: dict[str, ntcore.StringSubscriber] = {}
        self._speed = self.nt.get_double_topic("/Telemetry/Flywheel/speed").subscribe(-1.0)
        self._turn = 0

    def text(self, topic: str, type: str = "string") -> str:
        if topic not in self._subscribers:
            self._subscribers[topic] = self.nt.get_string_topic(topic).subscribe_ex(type, "")
        return self._subscribers[topic].get()

    def json(self, topic: str) -> dict:
        return json.loads(self.text(f"/raptaboard/{topic}", "json") or "{}")

    def speed(self) -> float:
        return self._speed.get()

    def show(self, page: str) -> None:
        self._open.set(page)

    def step(self, path: list[str], step: str, **more) -> None:
        self._turn += not more
        run = {"id": "run", "turn": self._turn, "path": path, "step": step, "open": True}
        self._run.set(json.dumps(run | more))


def until(what: str, condition) -> None:
    """Wait for it, and say so."""
    end = time.monotonic() + PATIENCE_S
    while not condition():
        if time.monotonic() > end:
            raise SystemExit(f"FAILED: {what}")
        time.sleep(0.01)
    print(f"ok: {what}", flush=True)


def check_command(cli: str) -> list[str]:
    """What raptaboard's check is called: `check`, or `checkout check` up to 0.8.1."""
    new = subprocess.run([cli, "check", "--help"], capture_output=True)
    return [cli, "check"] if new.returncode == 0 else [cli, "checkout", "check"]


def play(robot: Simulator, board: Dashboard, check: list[str]) -> None:
    def page(phase):
        return lambda: board.json("PageControls").get("phase") == phase

    def step(**expect):
        return lambda: expect.items() <= board.json("Checklists/Step").items()

    until("the page arrives", lambda: board.json("Pages/flywheel").get("title") == "Flywheel")
    kinds = ["enter", "confirm", "list", "watch", "run"]
    until(
        "so does the checklist",
        lambda: [s["kind"] for s in board.json("Checklists/Lists/after-match").get("steps", [])] == kinds,
    )
    until("and the menus", lambda: board.json("Menus/auto") and board.json("Menus/slow-driving"))
    until("and which library it is", lambda: board.text("/raptaboard/Library").startswith("raptaboardlib "))
    if check:
        subprocess.run(check, check=True)

    # A match: the robot's own button works, and no motor runs from the page.
    board.show("flywheel")
    robot.mode("teleop", enabled=True)
    feeding = board.nt.get_boolean_topic("/Telemetry/Feeder/running").subscribe(False)
    robot.bumper = robot.a = True
    until("the robot's own button feeds in Teleop", feeding.get)
    until("the page's button is blocked in Teleop", page("blocked"))
    time.sleep(0.5)
    assert board.speed() < 1, "the flywheel turned in Teleop"
    robot.bumper = robot.a = False
    robot.mode("teleop", enabled=False)
    until(
        "the checklist is offered after the match", lambda: board.text("/raptaboard/Checklists/Offer") == "after-match"
    )
    until("with a message", lambda: "Match over" in board.text("/Elastic/RobotNotifications"))

    # The page's button, in Utility mode.
    robot.mode("utility", enabled=True)
    until("Utility mode opens the page", lambda: board.text("/Elastic/SelectedTab") == "/raptaboard/Pages/flywheel")
    until("the page is ready", page("ready"))
    robot.a = True
    until("holding A spins the flywheel", lambda: board.speed() > 1900)
    robot.a = False
    until("letting go stops it", lambda: board.speed() < 50)
    robot.a = True
    until("holding A spins it again", lambda: board.speed() > 1000)
    robot.mode("utility", enabled=False)
    until("disabling stops it", lambda: board.speed() < 50)
    robot.mode("utility", enabled=True)
    time.sleep(0.5)
    assert board.speed() < 50, "it started again with A still down"
    robot.a = False

    # The checklist.
    board.step(["after-match", "feeder"], "beam")
    until("the beam step waits", step(phase="waiting", message="Block the beam"))
    robot.blocked = True
    until("a hand in the beam brings the question", step(phase="asking"))
    board.step(["after-match", "feeder"], "beam", answered=True)
    until("then the hand comes out", step(message="Now take your hand out"))
    robot.blocked = False
    until("and the step passes", step(phase="done", passed=True))
    board.step(["after-match", "feeder"], "wires")
    until("the wiring step watches the CAN bus", step(phase="asking", message="No problems so far"))
    board.step(["after-match", "feeder"], "wires", answered=True)
    until("and passes without errors", step(phase="done", passed=True))
    board.step(["after-match"], "spin")
    until("the flywheel step is ready", step(phase="ready"))
    robot.a = True
    until(
        "holding A runs it until the speed is right",
        lambda: "The robot saw" in board.json("Checklists/Step").get("message", ""),
    )
    time.sleep(1)
    assert step(phase="running")() and board.speed() > 1900, "it stopped before anyone could look at the speed"
    robot.a = False
    until("letting go ends the step", step(phase="done", passed=True))
    until("and stops the flywheel", lambda: board.speed() < 50)


def wait_until_free(port: int) -> None:
    """Another robot, such as one that's still stopping, would be tested instead of ours."""
    end = time.monotonic() + 30
    while True:
        try:
            socket.create_connection(("127.0.0.1", port), 1).close()
        except OSError:
            return
        if time.monotonic() > end:
            raise SystemExit(f"Something else uses port {port}: stop that robot first.")
        time.sleep(0.2)


def main() -> None:
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    parser.add_argument("--port", type=int, default=5810, help="the robot's NetworkTables port")
    parser.add_argument("--check", metavar="RAPTABOARD_CLI", help="also have it look the robot over")
    parser.add_argument("command", nargs="+", help="starts the robot, after --")
    args = parser.parse_args()
    check = [*check_command(args.check), "--address", "127.0.0.1", "--port", str(args.port)] if args.check else []
    for port in (args.port, WEBSOCKET[1]):
        wait_until_free(port)
    with tempfile.TemporaryFile("w+", errors="replace") as log:
        # In a group of its own, as Gradle and robotpy start the robot as another process.
        running = subprocess.Popen(args.command, stdout=log, stderr=subprocess.STDOUT, start_new_session=True)
        try:
            play(Simulator(running), Dashboard(args.port), check)
            if running.poll() is not None:
                raise SystemExit("FAILED: the robot's code stopped")
        except BaseException:
            log.seek(0)
            print("The robot's output:", log.read()[-5000:], sep="\n", file=sys.stderr)
            raise
        finally:
            try:
                os.killpg(running.pid, signal.SIGKILL)
            except (ProcessLookupError, PermissionError):
                pass  # It had stopped already.
            running.wait()
    print("The whole session went right.", flush=True)


if __name__ == "__main__":
    main()
