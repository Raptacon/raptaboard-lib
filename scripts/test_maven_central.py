"""Sends files to a pretend Maven Central. Written by Claude."""

import base64
import contextlib
import email
import io
import json
import os
import subprocess
import tempfile
import threading
import unittest
import zipfile
from http.server import BaseHTTPRequestHandler, HTTPServer
from pathlib import Path
from unittest import mock

import maven_central

PASSPHRASE = "a pass phrase"


class Central(BaseHTTPRequestHandler):
    states: list[str] = []
    asked: list[str] = []
    files: dict[str, bytes] = {}

    def do_POST(self) -> None:
        body = self.rfile.read(int(self.headers.get("Content-Length") or 0))
        assert self.headers["Authorization"] == "Bearer " + base64.b64encode(b"me:secret").decode()
        self.asked.append(f"{self.command} {self.path}")
        if "/upload" in self.path:
            form = email.message_from_bytes(
                b"Content-Type: " + self.headers["Content-Type"].encode() + b"\r\n\r\n" + body
            )
            part = form.get_payload()[0]
            assert part.get_param("name", header="Content-Disposition") == "bundle"
            with zipfile.ZipFile(io.BytesIO(part.get_payload(decode=True))) as zip:
                self.files.update({name: zip.read(name) for name in zip.namelist()})
            self._answer(201, "the-id")
        elif "/status" in self.path:
            state = self.states.pop(0)
            if state == "down":
                self._answer(503, "")
            else:
                self._answer(200, f'{{"deploymentState": "{state}", "errors": {{"a.jar": ["no javadoc"]}}}}')
        else:
            self._answer(204, "")

    do_DELETE = do_POST

    def _answer(self, code: int, text: str) -> None:
        self.send_response(code)
        self.send_header("Content-Length", str(len(text)))
        self.end_headers()
        self.wfile.write(text.encode())

    def log_message(self, *_) -> None:
        pass


class MavenCentralTest(unittest.TestCase):
    @classmethod
    def setUpClass(cls) -> None:
        # Short, as gpg's agent makes a socket in it.
        cls.home = cls.enterClassContext(tempfile.TemporaryDirectory(dir="/tmp"))
        gpg = ["gpg", "--homedir", cls.home, "--batch", "--quiet", "--pinentry-mode", "loopback"]
        gpg += ["--passphrase", PASSPHRASE]
        subprocess.run([*gpg, "--quick-generate-key", "Test", "ed25519", "sign", "never"], check=True, stderr=-3)
        key = subprocess.run([*gpg, "--armor", "--export-secret-keys"], check=True, stdout=-1).stdout.decode()
        server = HTTPServer(("127.0.0.1", 0), Central)
        threading.Thread(target=server.serve_forever, daemon=True).start()
        cls.addClassCleanup(server.server_close)
        cls.addClassCleanup(server.shutdown)
        secrets = {"MAVEN_USERNAME": "me", "MAVEN_PASSWORD": "secret"}
        secrets |= {"MAVEN_SIGNING_KEY": key, "MAVEN_SIGNING_PASSPHRASE": PASSPHRASE}
        cls.enterClassContext(mock.patch.dict(os.environ, secrets))
        cls.enterClassContext(mock.patch.object(maven_central, "SERVER", f"http://127.0.0.1:{server.server_port}"))
        cls.enterClassContext(mock.patch.object(maven_central, "CHECK_EVERY_S", 0.01))

    def setUp(self) -> None:
        self.repos = Path(self.enterContext(tempfile.TemporaryDirectory()))
        cpp = {"artifactId": "lib-cpp", "binaryPlatforms": ["linux", "mac"]}
        (self.repos / "RaptaboardLib.json").write_text(json.dumps({"cppDependencies": [cpp]}))
        self.repo = self.repos / "releases"
        folder = self.repo / "io/github/raptacon/lib/1.0"
        folder.mkdir(parents=True)
        for name in ("lib-1.0.jar", "lib-1.0.jar.md5", "lib-1.0.pom"):
            (folder / name).write_text(name)
        (folder.parent / "maven-metadata.xml").write_text("not for Maven Central")
        Central.asked.clear()
        Central.files.clear()

    def send(self, what: str, *states: str, artifacts: tuple[str, ...] = ("lib",)) -> str:
        Central.states[:] = states
        with contextlib.redirect_stdout(io.StringIO()) as said:
            maven_central.send(what, self.repos, artifacts)
        return said.getvalue()

    def test_a_trial_is_taken_back(self) -> None:
        said = self.send("trial", "PENDING", "down", "VALIDATING", "VALIDATED")
        self.assertIn("nothing was published", said)
        self.assertIn("publishingType=USER_MANAGED", Central.asked[0])
        self.assertEqual("DELETE /api/v1/publisher/deployment/the-id", Central.asked[-1])

    def test_a_refused_trial_says_why_and_is_taken_back(self) -> None:
        with self.assertRaisesRegex(SystemExit, "no javadoc"):
            self.send("trial", "FAILED")
        self.assertIn("DELETE", Central.asked[-1])

    def test_publishing_waits_until_it_is_out(self) -> None:
        self.send("publish", "VALIDATING", "PUBLISHING", "PUBLISHED")
        self.assertIn("publishingType=AUTOMATIC", Central.asked[0])
        self.assertFalse([each for each in Central.asked if "DELETE" in each])
        self.assertEqual([], Central.states)

    def test_every_file_but_the_checksums_is_signed(self) -> None:
        self.send("publish", "PUBLISHED")
        start = "io/github/raptacon/lib/1.0/lib-1.0"
        names = [".jar", ".jar.asc", ".jar.md5", ".pom", ".pom.asc"]
        self.assertEqual([start + each for each in names], sorted(Central.files))
        for name in (".jar", ".pom"):
            file, signature = self.repo / (start + name), self.repo / "signature"
            signature.write_bytes(Central.files[f"{start}{name}.asc"])
            subprocess.run(
                ["gpg", "--homedir", self.home, "--quiet", "--verify", signature, file], check=True, stderr=-3
            )

    def test_two_versions_are_a_mistake(self) -> None:
        (self.repo / "io/github/raptacon/lib/2.0").mkdir()
        with self.assertRaisesRegex(SystemExit, "one version"):
            self.send("publish")

    def test_cpp_goes_along_once_every_platform_is_there(self) -> None:
        folder = self.repo / "io/github/raptacon/lib-cpp/1.0"
        folder.mkdir(parents=True)
        kinds = ["headers", "sources", "linux", "linuxdebug", "linuxstatic", "linuxstaticdebug"]
        kinds += ["mac", "macdebug", "macstatic"]
        for kind in kinds:
            (folder / f"lib-cpp-1.0-{kind}.zip").write_text(kind)
        both = ("lib", "lib-cpp")
        with self.assertRaisesRegex(SystemExit, "Not built: lib-cpp-1.0-macstaticdebug.zip$"):
            self.send("publish", artifacts=both)
        self.assertEqual([], Central.asked)
        (folder / "lib-cpp-1.0-macstaticdebug.zip").write_text("mac")
        self.send("publish", "PUBLISHED", artifacts=both)
        self.assertEqual(1, len([each for each in Central.asked if "/upload" in each]))
        self.assertIn("io/github/raptacon/lib/1.0/lib-1.0.jar", Central.files)
        self.assertIn("io/github/raptacon/lib-cpp/1.0/lib-cpp-1.0-mac.zip.asc", Central.files)


if __name__ == "__main__":
    unittest.main()
