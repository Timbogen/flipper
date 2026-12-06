#!/bin/sh
# Publishes a new version: tags the current commit and pushes the tag. GitHub
# Actions (.github/workflows/release.yml) then builds the image and creates the
# release; flippers with AUTO_UPDATE="on" install it within 6 hours.
#
#   os/release.sh v0.2.0
set -e
cd "$(dirname "$0")/.."
VERSION="$1"
case "$VERSION" in v[0-9]*.[0-9]*.[0-9]*) ;; *) echo "usage: $0 vMAJOR.MINOR.PATCH" >&2; exit 2 ;; esac
[ -z "$(git status --porcelain)" ] || { echo "commit everything first" >&2; exit 1; }
git push origin HEAD
git tag -a "$VERSION" -m "$VERSION"
git push origin "$VERSION"
echo "Pushed $VERSION; the build runs at https://github.com/Timbogen/flipper/actions"
