#!/bin/sh
# SPDX-License-Identifier: GPL-3.0-or-later
# Copyright (C) 2026 Renan Lucas Vieira Hilário
#
# Proves the core is freestanding: every undefined symbol in engine/ and
# game/ objects must be defined by another core object, except the four
# routines compilers may emit on their own (memcpy, memset, memmove,
# memcmp). No libc, no libm, no malloc, no stdio.

set -eu
NM=${NM:-nm}
tmp=$(mktemp -d)
trap 'rm -rf "$tmp"' EXIT

for o in "$@"; do
    "$NM" -u "$o" | awk '{print $NF}'
done | sort -u > "$tmp/undef"

for o in "$@"; do
    "$NM" --defined-only "$o" | awk '$2 ~ /[TDBRC]/ {print $3}'
done | sort -u > "$tmp/def"

comm -23 "$tmp/undef" "$tmp/def" | grep -v -x -e memcpy -e memset -e memmove -e memcmp > "$tmp/external" || true

if [ -s "$tmp/external" ]; then
    echo "check-freestanding: FAILED — the core references outside symbols:"
    sed 's/^/  /' "$tmp/external"
    exit 1
fi
echo "check-freestanding: OK — $# objects, external symbols limited to mem{cpy,set,move,cmp}"
