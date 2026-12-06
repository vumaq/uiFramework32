#!/usr/bin/env bash
# uiFramework32: publish a release of a project from here, with your gh login: build the firmware and put it on the
# project's public releases repo, where its boards look for updates. (A GitHub Action can't publish to another repo
# without a long-lived token.) A project's tools/release.sh sets these, then runs this from the project's folder:
#
#   NAME      the sketch and its files: <NAME>/<NAME>.ino, <NAME>/version.h, release files <NAME>.bin and -full.bin
#   FQBN      the board to build for
#   RELEASES  the public repo, e.g. vumaq/valve32-releases
#   WHERE     where boards offer it, for the last line (e.g. "Admin > Firmware")
#   LIBS      (if it has one) the project's own folder of libraries, e.g. lib
#
# and passes on its argument: the release notes, a few short lines of what changed for the person using the board
# (boards show them under What's new), e.g.  tools/release.sh $'- Taps switch charts at once\n- Remove is red'
#
# It checks the version is new and everything is committed (uiFramework32 included), builds the pages (and the
# fonts and icons, with tools/make_assets.py if there is one) to check they're up to date, builds the firmware, tags
# the project v<version> and pushes the tag, then makes the release with <NAME>.bin (what boards install) and
# <NAME>-full.bin (for USB), with the notes given.
set -euo pipefail
: "${NAME:?}" "${FQBN:?}" "${RELEASES:?}" "${WHERE:=its settings page, under Firmware}"
notes="${1:-}"
[ -n "$notes" ] || { echo "give the release notes: a few short lines, e.g. tools/release.sh \$'- Faster\\n- Remove is red'"; exit 1; }

v=$(sed -n 's/^#define FW_VERSION "\(.*\)"/\1/p' "$NAME/version.h")
tag="v$v"
[ -n "$v" ] || { echo "no FW_VERSION in $NAME/version.h"; exit 1; }
[ -f uiFramework32/library.properties ] || { echo "uiFramework32 is missing: git submodule update --init"; exit 1; }
[ ! -L uiFramework32 ] || { echo "uiFramework32 is a link, not the submodule: git submodule update --init"; exit 1; }
[ -z "$(git status --porcelain)" ] || { echo "commit your changes first"; exit 1; }
[ -z "$(git -C uiFramework32 status --porcelain)" ] || { echo "uiFramework32 has changes: push them there first"; exit 1; }
git rev-parse -q --verify "refs/tags/$tag" >/dev/null && { echo "$tag is already tagged: set a new version in $NAME/version.h"; exit 1; }
gh release view "$tag" -R "$RELEASES" >/dev/null 2>&1 && { echo "$tag is already released on $RELEASES"; exit 1; }

python3 tools/make_page.py >/dev/null
[ ! -f tools/make_assets.py ] || python3 tools/make_assets.py >/dev/null
[ -z "$(git status --porcelain)" ] || { echo "the page or the fonts and icons were out of date: commit them, then run this again"; exit 1; }
out=build/release
rm -rf "$out"
arduino-cli compile --fqbn "$FQBN" ${LIBS:+--libraries "$LIBS"} --library uiFramework32 --build-path "$out" "$NAME"
mkdir -p "$out/assets"
cp "$out/$NAME.ino.bin" "$out/assets/$NAME.bin"
cp "$out/$NAME.ino.merged.bin" "$out/assets/$NAME-full.bin"

git tag -a "$tag" -m "$NAME $tag"
git push -q origin "$tag"
gh release create "$tag" "$out/assets/$NAME.bin" "$out/assets/$NAME-full.bin" -R "$RELEASES" \
  --title "$NAME $tag" --notes "$notes"
echo "released $tag on $RELEASES: boards offer it from $WHERE"
