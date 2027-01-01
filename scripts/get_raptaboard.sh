#!/bin/bash
# For CI: downloads the raptaboard release that the workflow names, and prints where its raptaboard-cli is.
set -euo pipefail
package="raptaboard-${RAPTABOARD_VERSION}-linux-x64"
curl -sSfL -o /tmp/raptaboard.tar.gz \
  "https://github.com/tuffinmuffin/raptaboard/releases/download/v${RAPTABOARD_VERSION}/$package.tar.gz"
echo "${RAPTABOARD_SHA256}  /tmp/raptaboard.tar.gz" | sha256sum --check --quiet - >&2
tar -xzf /tmp/raptaboard.tar.gz -C /tmp
echo "/tmp/$package/raptaboard-cli"
