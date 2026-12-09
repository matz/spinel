#!/bin/sh
# N methods exercising nullable-key/value Hash widening across literals,
# local index stores (with a non-escaping copy), and returned Hash literals
# (both passed to a builtin and assigned to a caller local).
# widen_nullable_keyed_hash_literals must batch escape/target/block-param/read
# scans and use indexed call/write/parent lookups rather than rescanning per site.
n=${1:-50}
echo 'def ni(x) = x > 0 ? x : nil'
i=0
while [ "$i" -lt "$n" ]; do
  echo "def m$i; h = { 1 => ni(1) }; h[1]; end"
  echo "def s$i; h = Hash.new; h[1] = 1; h[ni(1)] = 2; c = h; c[1]; end"
  echo "def r$i; { 1 => ni(1) }; end"
  echo "def a$i; h = {}; h[ni(1)] = 1; h; end"
  i=$((i + 1))
done
i=0
while [ "$i" -lt "$n" ]; do
  echo "m$i; s$i; p r$i; h$i = r$i; p h$i[1]; ah$i = a$i; p ah$i[1]"
  i=$((i + 1))
done
