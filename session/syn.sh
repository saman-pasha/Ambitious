#!/bin/bash
# syn.sh TREE UNIT...: the units' syntax checked with the development compiler, silent when right
S=/tmp/claude-0/s/892025117140/scratchpad; cd "$1" || exit 1; shift
export AMB_ROOT=$PWD; . toolchain/env.sh >/dev/null 2>&1
for u in "$@"; do $S/cicilang-fast/bin/cicilang $AMB_CICILANG_FLAGS -fsyntax-only -c src/$u.c 2>&1 | grep -v '^\s*$' | cut -c1-260 | sed "s|^|$u: |"; done
