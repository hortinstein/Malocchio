#!/usr/bin/env bash
set -euo pipefail
root=$(cd "$(dirname "$0")/.." && pwd)
rev=9c2c9388771be059df9e2ffd4c8fae636cd26199
source_dir=${DX_SOURCE:-"$root/.engine/devilutionx"}
build_dir=${DX_BUILD:-"$root/.engine/build"}
if [[ ! -d "$source_dir" ]]; then
  git init -q "$source_dir"
  git -C "$source_dir" fetch --depth 1 https://github.com/diasurgical/DevilutionX.git "$rev"
  git -C "$source_dir" checkout --detach FETCH_HEAD
fi
[[ $(git -C "$source_dir" rev-parse HEAD) == "$rev" ]] || { echo "Expected DevilutionX $rev"; exit 1; }
git -C "$source_dir" diff --exit-code HEAD
emcmake cmake -G Ninja -S "$source_dir" -B "$build_dir" \
  -DCMAKE_PROJECT_DevilutionX_INCLUDE="$root/engine/attach.cmake" \
  -DNONET=ON -DNOSOUND=ON -DBUILD_TESTING=OFF -DDEVILUTIONX_STATIC_LUA=ON \
  -DCMAKE_BUILD_TYPE=Release -DCMAKE_CXX_FLAGS_RELEASE="-O1 -DNDEBUG" -DCMAKE_C_FLAGS_RELEASE="-O1 -DNDEBUG"
cmake --build "$build_dir" --target devilutionx -j "${JOBS:-3}"
git -C "$source_dir" diff --exit-code HEAD
mkdir -p "$root/dist/engine"
cp "$build_dir"/devilutionx.{js,wasm,data} "$root/dist/engine/"
cp "$source_dir/LICENSE.md" "$root/dist/engine/DevilutionX-LICENSE.md"
cp "$root/engine/NOTICE.md" "$root/dist/engine/"
