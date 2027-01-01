#!/usr/bin/env python3
"""Sign what `./gradlew publish` made, and send it to Maven Central. The release workflow runs it.

Usage: python3 scripts/maven_central.py (trial | publish) wpilib/build/repos raptaboardlib-java raptaboardlib-cpp

`trial` has Maven Central check the files, then takes them back: nothing is published. `publish` is for good: Maven Central
never removes or replaces a version. It waits until the files can be downloaded. Everything goes in one upload, so it's all published or nothing is.

The C++ library is built on several systems. All the platforms that the vendordep file names have to be there.

From the environment: MAVEN_USERNAME and MAVEN_PASSWORD (a user token from https://central.sonatype.com/account),
MAVEN_SIGNING_KEY (`gpg --armor --export-secret-keys`) and MAVEN_SIGNING_PASSPHRASE.

Written by Claude.
"""

import argparse
import base64
import io
import json
import os
import subprocess
import tempfile
import time
import urllib.error
import urllib.request
import uuid
import zipfile
from pathlib import Path

SERVER = "https://central.sonatype.com"
API = "/api/v1/publisher"
GROUP = "io/github/raptacon"
CHECK_EVERY_S = 10.0
PATIENCE_S = {"trial": 15 * 60, "publish": 90 * 60}


class Signer:
    """Signs with the key from the environment, in a keyring of its own."""

    def __init__(self, home: str) -> None:
        self._gpg = ["gpg", "--homedir", home, "--batch", "--yes", "--quiet"]
        subprocess.run([*self._gpg, "--import"], input=os.environ["MAVEN_SIGNING_KEY"].encode(), check=True)

    def sign(self, data: bytes) -> bytes:
        with tempfile.TemporaryDirectory() as folder:
            file = Path(folder, "file")
            file.write_bytes(data)
            subprocess.run(
                [*self._gpg, "--pinentry-mode", "loopback", "--passphrase-fd", "0", "--armor", "--detach-sign", file],
                input=os.environ.get("MAVEN_SIGNING_PASSPHRASE", "").encode(),
                check=True,
            )
            return Path(folder, "file.asc").read_bytes()


def version_folder(repos: Path, artifact: str) -> Path:
    versions = [each for each in (repos / "releases" / GROUP / artifact).glob("*") if each.is_dir()]
    if len(versions) != 1:
        raise SystemExit(f"Expected one version of {artifact} in {repos}, found {[each.name for each in versions]}.")
    return versions[0]


def check_platforms(repos: Path, artifacts: list[str]) -> None:
    """A platform that the vendordep file names, and that isn't there, would fail for teams only later."""
    for cpp in json.loads((repos / "RaptaboardLib.json").read_text())["cppDependencies"]:
        artifact = cpp["artifactId"]
        if artifact not in artifacts:
            continue
        folder = version_folder(repos, artifact)
        kinds = [each + kind for each in cpp["binaryPlatforms"] for kind in ("", "debug", "static", "staticdebug")]
        names = [f"{artifact}-{folder.name}-{kind}.zip" for kind in ["headers", "sources", *kinds]]
        if missing := [name for name in names if not (folder / name).is_file()]:
            raise SystemExit(f"Not built: {', '.join(missing)}")


def bundle(repos: Path, artifacts: list[str], sign) -> bytes:
    """One version of each artifact, laid out as in a Maven repository, with a signature for each file."""
    out = io.BytesIO()
    with zipfile.ZipFile(out, "w", zipfile.ZIP_DEFLATED) as zip:
        for artifact in artifacts:
            for file in sorted(version_folder(repos, artifact).iterdir()):
                name = file.relative_to(repos / "releases").as_posix()
                zip.write(file, name)
                # Gradle made the checksums, which need no signature.
                if file.suffix not in (".md5", ".sha1", ".sha256", ".sha512"):
                    zip.writestr(name + ".asc", sign(file.read_bytes()))
    return out.getvalue()


def ask(method: str, path: str, body: bytes = b"", kind: str = "") -> str:
    token = base64.b64encode(f"{os.environ['MAVEN_USERNAME']}:{os.environ['MAVEN_PASSWORD']}".encode()).decode()
    request = urllib.request.Request(SERVER + API + path, body, {"Authorization": f"Bearer {token}"}, method=method)
    if kind:
        request.add_header("Content-Type", kind)
    with urllib.request.urlopen(request, timeout=300) as answer:
        return answer.read().decode()


def upload(name: str, data: bytes, publishing: str) -> str:
    edge = uuid.uuid4().hex
    head = (
        f'--{edge}\r\nContent-Disposition: form-data; name="bundle"; filename="{name}.zip"\r\n'
        "Content-Type: application/octet-stream\r\n\r\n"
    )
    body = head.encode() + data + f"\r\n--{edge}--\r\n".encode()
    return ask(
        "POST", f"/upload?name={name}&publishingType={publishing}", body, f"multipart/form-data; boundary={edge}"
    ).strip()


def wait(deployment: str, until: str, patience_s: float) -> dict:
    """Wait for the state, or for FAILED."""
    end = time.monotonic() + patience_s
    before = ""
    while True:
        try:
            status = json.loads(ask("POST", f"/status?id={deployment}"))
        except OSError as problem:
            if isinstance(problem, urllib.error.HTTPError) and problem.code < 500:
                raise
            status = {"deploymentState": f"no answer ({problem})"}
        state = status["deploymentState"]
        if state != before:
            print(state, flush=True)
            before = state
        if state in (until, "FAILED"):
            return status
        if time.monotonic() > end:
            raise SystemExit(f"Gave up waiting. See https://central.sonatype.com/publishing (deployment {deployment}).")
        time.sleep(CHECK_EVERY_S)


def send(what: str, repos: Path, artifacts: list[str]) -> None:
    check_platforms(repos, artifacts)
    with tempfile.TemporaryDirectory() as home:
        data = bundle(repos, artifacts, Signer(home).sign)
    print(f"Uploading {' and '.join(artifacts)}, {len(data) / 1e6:.1f} MB", flush=True)
    trial = what == "trial"
    deployment = upload("raptaboardlib", data, "USER_MANAGED" if trial else "AUTOMATIC")
    status = wait(deployment, "VALIDATED" if trial else "PUBLISHED", PATIENCE_S[what])
    if trial:
        ask("DELETE", f"/deployment/{deployment}")
        print("Taken back: nothing was published.", flush=True)
    if status["deploymentState"] == "FAILED":
        raise SystemExit(f"Maven Central refused it: {json.dumps(status.get('errors'), indent=2)}")


def main() -> None:
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    parser.add_argument("what", choices=["trial", "publish"])
    parser.add_argument("repos", type=Path, help="Gradle's build/repos, with the vendordep file and releases/")
    parser.add_argument("artifacts", nargs="+", help="such as raptaboardlib-java")
    args = parser.parse_args()
    send(args.what, args.repos, args.artifacts)


if __name__ == "__main__":
    main()
