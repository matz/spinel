#!/bin/sh
# Standalone LIR core unit test + symbol-isolation check (nm -u).
set -eu

./build/lir-unit-test

leaks=$(nm -u build/csrc/lir.o build/csrc/lir_plan.o build/csrc/lir_emit.o | \
  grep -vE '^[[:space:]]*(U[[:space:]]+)?_?lir_' | \
  grep -E '(^|[[:space:]])(U[[:space:]]+)?_?(comp_|nt_|cplan_|an_|repr_|emit_|bop_|ty_|holder_)' || true)
if [ -n "$leaks" ]; then
  echo "lir-unit-test: FAIL compiler symbol leaked into LIR core objects:" >&2
  printf '%s\n' "$leaks" >&2
  exit 1
fi
