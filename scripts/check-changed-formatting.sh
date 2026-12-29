#!/bin/bash

# SPDX-FileCopyrightText: 2026 Terrino contributors
#
# SPDX-License-Identifier: CC0-1.0

# Checks the clang-format style of every C++ line that Terrino has changed or
# added since the upstream commit below. Most upstream files don't follow
# .clang-format, and reformatting them would make upstream changes hard to merge.
#
# After merging a newer upstream version, set UPSTREAM to the merged upstream commit.
#
# Usage: scripts/check-changed-formatting.sh [--fix]
# Needs: pip install clang-format==19.1.7

set -euo pipefail

UPSTREAM="5af39aa5d1b5ab92ba168a56fadd822ce9550537"
PATHS=(src tests/src benchmarks/src mocks/include
    lib/twitch-eventsub-ws/include lib/twitch-eventsub-ws/src)

cd "$(git rev-parse --show-toplevel)"

if ! command -v git-clang-format >/dev/null; then
    >&2 echo "git-clang-format is missing. Run: pip install clang-format==19.1.7"
    exit 2
fi
if ! git cat-file -e "$UPSTREAM^{commit}" 2>/dev/null; then
    git fetch --quiet --depth=1 origin "$UPSTREAM"
fi

if [ "${1:-}" = "--fix" ]; then
    # exits with 1 when it changed something
    git clang-format --force --extensions hpp,cpp "$UPSTREAM" -- "${PATHS[@]}" || [ $? = 1 ]
    exit 0
fi

# exits with 1 when there is something to format, so judge by the output
status=0
output=$(git clang-format --diff --extensions hpp,cpp "$UPSTREAM" -- "${PATHS[@]}") || status=$?
if [ "$status" -gt 1 ]; then
    >&2 echo "git clang-format failed with exit code $status"
    exit "$status"
fi

case "$output" in
"" | "no modified files to format" | *"did not modify any files")
    [ "$status" = 0 ] || exit "$status"
    echo "All lines changed by Terrino are formatted correctly."
    ;;
*)
    echo "$output"
    >&2 echo "Some changed lines aren't formatted. Run: scripts/check-changed-formatting.sh --fix"
    exit 1
    ;;
esac
