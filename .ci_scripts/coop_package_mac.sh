#!/usr/bin/env bash
# Makes the two files a Mac player of the co-op version can get, from the app that was just built:
#
#   deploy/Caesar3-Coop-Mac.zip   for installing by hand: the disk image, the read-me, the licence and
#                                 the source code of exactly this build
#   deploy/update-mac.zip         what a game that updates itself downloads: the app alone
#
# Run from the top folder of the source after the build (build/augustus.app and build/augustus.dmg).
# Neither file holds anything of Caesar 3 itself: every player needs their own copy of the game.
set -e

# The commit of Augustus this version is based on
BASE=242a09094
P=pkg/Caesar3-Coop-Mac

rm -rf deploy pkg
mkdir -p deploy "$P/source"

cp build/augustus.dmg "$P/Caesar 3 Co-op.dmg"
cp LICENSE.txt "$P/LICENSE.txt"
cp res/coop/readme-mac.txt "$P/READ ME FIRST.txt"

# The source: every file of this commit. The manuals (80 MB of PDF files) are left out: they are not needed
# to build and are unchanged. The video library ext/easyav1 is a project of its own that Augustus links to.
git archive --format=zip -9 --prefix=augustus-coop/ -o "$P/source/augustus-coop-source.zip" HEAD \
    . ':(exclude)res/manual' ':(exclude)res/translated_manuals'
git diff "$BASE" HEAD -- . ':(exclude).github' > "$P/source/changes-to-augustus.patch"
easyav1=$(git ls-tree HEAD ext/easyav1 | awk '{print $3}')
cat > "$P/source/ABOUT THE SOURCE.txt" <<EOF
This program is a changed version of Augustus, the open-source engine for Caesar 3.
Augustus is licensed under the GNU Affero General Public License version 3 (see LICENSE.txt),
which says that whoever receives the program also receives its source code. Here it is.

augustus-coop-source.zip   the complete source code this app was built from
                           (commit $(git rev-parse HEAD) of
                           https://github.com/LuanBosch/caesar3-coop; the manuals of Augustus
                           are left out: they are unchanged)
changes-to-augustus.patch  only the changes, against Augustus commit
                           $BASE from https://github.com/Keriew/augustus

The video library in ext/easyav1 is a project of its own (https://github.com/crudelios/easyav1,
commit $easyav1). Put it in ext/easyav1 before building.

New files of the co-op version are in src/multiplayer and src/window/multiplayer_*.
To build on a Mac: CMake, the Xcode command line tools and the SDL2 and SDL2_mixer frameworks,
as for Augustus itself (doc/BUILDING.md). The build recipe that made this app is
.github/workflows/coop-mac.yml.
EOF

# The disk image is compressed already
(cd pkg && zip -q -r -1 ../deploy/Caesar3-Coop-Mac.zip Caesar3-Coop-Mac)
# ditto keeps the links inside the app and its signature, which a plain zip would not
/usr/bin/ditto -c -k --keepParent build/augustus.app deploy/update-mac.zip

ls -la deploy
unzip -l deploy/Caesar3-Coop-Mac.zip
echo "source files: $(unzip -l "$P/source/augustus-coop-source.zip" | tail -1)"
# Nothing of Caesar 3 itself may be inside: its data files would have these names
if unzip -l deploy/Caesar3-Coop-Mac.zip | grep -i -E "c3\.eng|c3_mm\.eng|c3\.sg2|c3_model\.txt|\.sav$"; then
    echo "files of Caesar 3 itself are in the package"
    exit 1
fi
