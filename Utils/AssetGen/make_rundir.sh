#!/bin/bash
# Copyright (c) Martin Schweiger
# Licensed under the MIT License
#
# An isolated Orbiter run directory for comparison renders: a symlink tree of the build
# tree (cp -rs), with real copies of Orbiter.cfg and of each file given after the two
# directories (paths relative to the build tree), so they can be overridden without
# touching the build tree (other runs and ctest share it).
#   Utils/AssetGen/make_rundir.sh <build tree> <rundir> [file ...]
set -e
src=$(realpath "$1"); dst="$2"; shift 2
if [ ! -d "$dst" ]; then
	mkdir -p "$(dirname "$dst")"
	cp -rs "$src" "$dst"
fi
dst=$(realpath "$dst")
for f in Orbiter.cfg "$@"; do
	if [ -L "$dst/$f" ] || [ ! -e "$dst/$f" ]; then
		rm -f "$dst/$f"
		mkdir -p "$(dirname "$dst/$f")"
		[ -e "$src/$f" ] && cp "$src/$f" "$dst/$f" || true
	fi
done
# the executable resolves its own directory: a real copy keeps the run directory its root
[ -L "$dst/Orbiter" ] && cp --remove-destination "$src/Orbiter" "$dst/Orbiter"
echo "$dst"
