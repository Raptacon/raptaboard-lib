#!/usr/bin/env python3
"""Sign what `./gradlew publish` made, and send it to Maven Central. The release workflow runs it.

Usage: python3 scripts/maven_central.py (trial | publish) wpilib/build/repos/releases raptaboardlib-java

`trial` has Maven Central check the files, then takes them back: nothing is published. `publish` is for good: Maven Central
never removes or replaces a version. It waits until the files can be downloaded.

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


def bundle(repo: Path, artifact: str, sign) -> bytes:
    """One version of one artifact, laid out as in a Maven repository, with a signature for each file."""
    versions = [each for each in (repo / GROUP / artifact).glob("*") if each.is_dir()]
    if len(versions) != 1:
        raise SystemExit(f"Expected one version of {artifact} in {repo}, found {[each.name for each in versions]}.")
    out = io.BytesIO()
    with zipfile.ZipFile(out, "w", zipfile.ZIP_DEFLATED) as zip:
        for file in sorted(versions[0].iterdir()):
            name = file.relative_to(repo).as_posix()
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


def send(what: str, repo: Path, artifact: str) -> None:
    with tempfile.TemporaryDirectory() as home:
        data = bundle(repo, artifact, Signer(home).sign)
    print(f"Uploading {artifact}, {len(data) / 1e6:.1f} MB", flush=True)
    trial = what == "trial"
    deployment = upload(artifact, data, "USER_MANAGED" if trial else "AUTOMATIC")
    status = wait(deployment, "VALIDATED" if trial else "PUBLISHED", PATIENCE_S[what])
    if trial:
        ask("DELETE", f"/deployment/{deployment}")
        print("Taken back: nothing was published.", flush=True)
    if status["deploymentState"] == "FAILED":
        raise SystemExit(f"Maven Central refused it: {json.dumps(status.get('errors'), indent=2)}")


def main() -> None:
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    parser.add_argument("what", choices=["trial", "publish"])
    parser.add_argument("repo", type=Path, help="the folder that Gradle published to")
    parser.add_argument("artifact", help="such as raptaboardlib-java")
    args = parser.parse_args()
    send(args.what, args.repo, args.artifact)


if __name__ == "__main__":
    main()
