#!/bin/sh
# A file required in a branch that analysis drops (`if defined?(X)`) never
# runs: its methods are never defined, so their nodes keep scope 0. An
# `instance_variable_set` in one (a C extension's ivar stub, as sqlite3's
# `@sql`) is no write of the program's. It gave every class a boxed slot of
# its name late in the analysis: a reader of that name then answered boxed,
# and a parameter its value fed had been bound narrower, so a dispatch on a
# boxed receiver lost the method's arm and raised NoMethodError. Checks that
# the reader keeps its String. Run from the Spinel root.
set -eu
SPINEL=${SPINEL:-bin/spinel}
mkdir -p build
tmp=$(mktemp -d build/dropped-file-ivar-set.XXXXXX)
trap 'rm -rf "$tmp"' EXIT HUP INT TERM

cat > "$tmp/lib.rb" <<'RB'
def stub_set(r, a0)
  r.instance_variable_set(:@sql, a0)
end
RB
cat > "$tmp/main.rb" <<'RB'
require_relative "lib" if defined?(DROPPED_FILE_FLAG)

class Ident
  attr_reader :sql

  def initialize(sql)
    @sql = sql
  end
end

def quote(name)
  return name.sql if name.is_a?(Ident)
  "\"#{name}\""
end

puts quote(Ident.new("t.id"))
puts quote("k")
RB
if ! "$SPINEL" "$tmp/main.rb" -c -o "$tmp/main.c" > "$tmp/log" 2>&1; then
  tail -n 5 "$tmp/log" >&2
  echo "dropped-file-ivar-set-test: FAIL (main.rb did not compile)"
  exit 1
fi
grep -q 'sp_String \* sp_quote(' "$tmp/main.c" || {
  echo "dropped-file-ivar-set-test: FAIL (a dropped file's instance_variable_set boxed Ident#sql)"
  exit 1
}
# The same write from a loaded file must still register and update the slot.
cat > "$tmp/live.rb" <<'RB'
require_relative "lib"
class Live
  attr_reader :sql
end
obj = Live.new
stub_set(obj, "active")
puts obj.sql
RB
"$SPINEL" "$tmp/live.rb" -o "$tmp/live"
"$tmp/live" > "$tmp/out"
grep -qx active "$tmp/out"
echo "dropped-file-ivar-set-test: pass"
