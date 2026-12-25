#!/bin/sh
set -eu
cd "$(dirname "$0")"
export JIELI_TOOLCHAIN="${JIELI_TOOLCHAIN:-$HOME/.jieli/toolchain}"
exec "${PYTHON:-python3}" base/tools/build.py app "$@"
