#!/bin/bash
# Run from the repository root with Qt, CMake and Ninja on PATH.
set -euo pipefail
tag=${1:?Expected vX.Y.Z}
[[ "$tag" =~ ^v[0-9]+\.[0-9]+\.[0-9]+$ ]]
[[ "$(uname -sm)" == "Darwin arm64" ]]
version=${tag#v}
parent=$(git rev-parse "refs/tags/$tag^{commit}")
branch="refs/heads/codex/release-$tag"
mkdir -p release
work=$(mktemp -d "$PWD/release/$tag-XXXXXX")
git archive "$parent" qt packaging | tar -xf - -C "$work"
(
  cd "$work"
  export SHELL=/bin/bash
  cmake -S qt -B checks -G Ninja -DCMAKE_BUILD_TYPE=Release -DTL_CHECK=ON
  cmake --build checks
  for check in ui safety group layout transfer-view migration; do
    checks/terminal "--$check-check"
  done
  cmake -S qt -B build -G Ninja -DCMAKE_BUILD_TYPE=Release -DTL_CHECK=OFF -DTL_RELEASE="$version"
  cmake --build build
  python3 qt/package.py "$version"
)
archive="t-launcher-qt-$version-macos-arm64.zip"
(cd "$work/packages" && shasum -a 256 -c "$archive.sha256")
# Keep the release ZIP out of main and leave the user's index and worktree intact.
export GIT_INDEX_FILE="$work/index"
git read-tree "$parent"
for file in "$archive" "$archive.sha256"; do
  blob=$(git hash-object -w "$work/packages/$file")
  git update-index --add --cacheinfo "100644,$blob,mac-package/$file"
done
commit=$(git commit-tree "$(git write-tree)" -p "$parent" -m "Stage local macOS package for $tag")
git push --atomic origin "refs/tags/$tag" "$commit:$branch"
