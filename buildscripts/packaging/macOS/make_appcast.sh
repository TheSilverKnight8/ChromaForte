#!/usr/bin/env bash
# Signs a disk image and writes the list of updates (Sparkle's "appcast") that installed copies of Chromaforte read.
#
# Usage: UPDATE_SIGNING_KEY=<key> make_appcast.sh <dmg> <build number> <address of the dmg> > appcast.xml
#
# The key is 32 random bytes in base64: the kind of private key that Sparkle's own tools make (Ed25519). Its public
# half is update_public_key.txt. An installed copy only accepts an update that fits the public key it was built with,
# so changing the key means that every installed copy has to be replaced by hand once.
set -euo pipefail

DMG=$1
BUILD=$2
URL=$3
HERE=$(cd "$(dirname "$0")" && pwd)
VERSION=$(sed -n 's/^set(CHROMAFORTE_VERSION "\(.*\)")/\1/p' "$HERE/../../../version.cmake")

if [ -z "${UPDATE_SIGNING_KEY:-}" ]; then
    echo "error: the repository secret UPDATE_SIGNING_KEY is missing" >&2
    exit 1
fi

# The key in the form that OpenSSL reads. It stays in memory.
KEY_PEM=$({ printf '\x30\x2e\x02\x01\x00\x30\x05\x06\x03\x2b\x65\x70\x04\x22\x04\x20'; printf %s "$UPDATE_SIGNING_KEY" | base64 -d; } | openssl pkey -inform DER)
PUBLIC_KEY=$(openssl pkey -in <(printf '%s\n' "$KEY_PEM") -pubout -outform DER | tail -c 32 | base64)

if [ "$PUBLIC_KEY" != "$(cat "$HERE/update_public_key.txt")" ]; then
    echo "error: UPDATE_SIGNING_KEY does not belong to update_public_key.txt. Its public key is $PUBLIC_KEY" >&2
    exit 1
fi

SIGNATURE=$(openssl pkeyutl -sign -rawin -inkey <(printf '%s\n' "$KEY_PEM") -in "$DMG" | base64 | tr -d '\n')
LENGTH=$(wc -c < "$DMG" | tr -d ' ')

cat <<XML
<?xml version="1.0" encoding="utf-8"?>
<rss version="2.0" xmlns:sparkle="http://www.andymatuschak.org/xml-namespaces/sparkle">
  <channel>
    <title>Chromaforte</title>
    <item>
      <title>Chromaforte $VERSION</title>
      <pubDate>$(LC_ALL=C date -u '+%a, %d %b %Y %H:%M:%S +0000')</pubDate>
      <sparkle:version>$BUILD</sparkle:version>
      <sparkle:shortVersionString>$VERSION</sparkle:shortVersionString>
      <enclosure url="$URL" length="$LENGTH" type="application/octet-stream" sparkle:edSignature="$SIGNATURE" />
    </item>
  </channel>
</rss>
XML
