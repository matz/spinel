#!/bin/sh
# A freeze on a boxed receiver marks freeze_observed only the classes the
# receiver can hold (vt_freeze_marks). An ivar write of a marked class
# observes its inspect (FrozenError's message), so a class whose ivar order
# initialize does not prove keeps a rank per ivar (_sp_set_*, _sp_ord). A
# String-or-nil's freeze must leave Model without them; a freeze that may
# reach a Model must keep them. Run from the Spinel root.
set -eu
SPINEL=${SPINEL:-bin/spinel}
mkdir -p build
tmp=$(mktemp -d build/freeze-poly-bound.XXXXXX)
trap 'rm -rf "$tmp"' EXIT HUP INT TERM

model() {
  cat <<'RB'
class Model
  def initialize(id, name)
    @id = id
    @name = name if name
    @email = "x"
  end
  def show = "#{@id} #{@email}"
end
m = Model.new(1, "n")
puts m.show
RB
}
# Model's struct, from the generated C: the count of rank fields in it
ranks() {
  "$SPINEL" "$1" -c -o "$1.c" > "$1.log" 2>&1 || { tail -n 5 "$1.log" >&2; echo "freeze-poly-bound-test: FAIL ($1 did not compile)"; exit 1; }
  awk '/^struct sp_Model_s \{/ { on = 1 } on && /_sp_(set_|ord)/ { n++ } on && /^\}/ { exit } END { print n + 0 }' "$1.c"
}
{ model; echo 'x = [nil, "A"][ARGV.size + 1]'; echo 'x.freeze'; } > "$tmp/str.rb"
{ model; echo 'x = [m, "A"][ARGV.size]'; echo 'x.freeze'; } > "$tmp/obj.rb"
n=$(ranks "$tmp/str.rb")
[ "$n" -eq 0 ] || { echo "freeze-poly-bound-test: FAIL (a String-or-nil's freeze gave Model $n rank fields)"; exit 1; }
n=$(ranks "$tmp/obj.rb")
[ "$n" -gt 0 ] || { echo "freeze-poly-bound-test: FAIL (a freeze that may reach a Model left it no rank fields)"; exit 1; }
echo "freeze-poly-bound-test: ok"
