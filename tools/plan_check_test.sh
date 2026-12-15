#!/bin/sh
# The summary must still reject each kind of discrepancy on its own.
set -eu
cd "$(dirname "$0")/.."
export STRICT_PROGRAMS=test/pinned.rb
export STRICT_UCALL_PROGRAMS=test/call_plan_conversion.rb
report() {
  printf '%s\n' 'test/pinned.rb: plan-check: cplan-served: dispatch 3' \
    'test/pinned.rb: plan-check: cplan-served: dispatch 4' \
    'test/call_plan_conversion.rb: plan-check: conversion-agree: node 1' "$@" |
    awk -f tools/plan_check.awk
}
reject() {
  rc=0
  report "$1" >/dev/null || rc=$?
  [ "$rc" = 1 ] || { echo "plan-check: expected rejection of $1, got $rc"; exit 1; }
}

out=$(report 'test/free.rb: plan-check: ucall-unrecorded: node 1')
echo "$out" | grep -qF 'dispatch: 7 served, 0 fallbacks, 0 conflicts, 0 missing'
for kind in conflict unrecorded respecialized conversion-conflict ucall-conflict ucall-respecialized \
  cplan-conflict cplan-fallback cplan-missing poly-conflict poly-missing poly-extra refuse-wrong iter-row-error name-index; do
  reject "test/free.rb: plan-check: $kind: dispatch node 1"
done
reject 'test/pinned.rb: plan-check-exit: 1'
reject 'test/call_plan_conversion.rb: plan-check: ucall-unrecorded: node 1'
reject 'test/call_plan_conversion.rb: plan-check-exit: 1'
