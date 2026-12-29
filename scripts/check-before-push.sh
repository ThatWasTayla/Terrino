#!/bin/bash

# SPDX-FileCopyrightText: 2026 Terrino contributors
#
# SPDX-License-Identifier: CC0-1.0

# Runs the same checks as the "Lint" and "Check formatting" workflows.
# Commit first: files git doesn't know about yet aren't checked for C++ style.
#
# Needs: dos2unix, Node.js, and pip install clang-format==19.1.7

set -uo pipefail

cd "$(git rev-parse --show-toplevel)" || exit 1

logs=$(mktemp -d)
trap 'rm -rf "$logs"' EXIT

names=()
pids=()
run() {
    names+=("$1")
    shift
    "$@" >"$logs/${#pids[@]}" 2>&1 &
    pids+=($!)
}

run "C++ formatting" ./scripts/check-changed-formatting.sh
run "Line endings" ./scripts/check-line-endings.sh
run "Prettier" npx --yes prettier@3.8.1 --check .
run "Theme files" npx --yes ajv-cli validate --all-errors -s docs/ChatterinoTheme.schema.json -d "resources/themes/*.json"

fail=0
for i in "${!pids[@]}"; do
    if wait "${pids[$i]}"; then
        echo "ok: ${names[$i]}"
    else
        fail=1
        echo "FAILED: ${names[$i]}"
        cat "$logs/$i"
    fi
done

if [ "$fail" != 0 ]; then
    >&2 echo "Some checks failed, see above."
    exit 1
fi
echo "All checks passed."
