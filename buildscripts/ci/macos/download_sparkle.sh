#!/usr/bin/env bash
# Fetches Sparkle (https://sparkle-project.org), which installs Chromaforte's updates, to $SPARKLE_DIR
set -euo pipefail

VERSION=2.11.1
SHA256=d1ab0b72bb04127d1bc3c530a65521a69399149c772d18937e4b5a18a73ade98

mkdir -p "$SPARKLE_DIR"
cd "$SPARKLE_DIR"
curl -fsSL --retry 5 -o Sparkle.tar.xz "https://github.com/sparkle-project/Sparkle/releases/download/$VERSION/Sparkle-$VERSION.tar.xz"
echo "$SHA256  Sparkle.tar.xz" | shasum -a 256 -c -
tar -xf Sparkle.tar.xz ./Sparkle.framework ./LICENSE
