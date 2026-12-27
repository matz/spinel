#!/bin/sh
# Object#inspect through a super in an inspect of the program's, or through a
# version dispatcher's else arm, shows the ivars of an object only of a class
# whose inspect runs that method (an_presence_supers). A class an inspect
# never reaches keeps no ivar rank (_sp_set_*, _sp_ord); one Object#inspect
# may show keeps them. Run from the Spinel root.
set -eu
SPINEL=${SPINEL:-bin/spinel}
mkdir -p build
tmp=$(mktemp -d build/inspect-super-reach.XXXXXX)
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
# the rank fields in Model's struct, from the generated C
ranks() {
  "$SPINEL" "$1" -c -o "$1.c" > "$1.log" 2>&1 || { tail -n 5 "$1.log" >&2; echo "inspect-super-reach-test: FAIL ($1 did not compile)" >&2; exit 1; }
  awk '/^struct sp_Model_s \{/ { on = 1; found = 1 } on && /_sp_(set_|ord)/ { n++ } on && /^\}/ { exit } END { if (!found) exit 1; print n + 0 }' "$1.c" ||
    { echo "inspect-super-reach-test: FAIL ($1: no struct sp_Model_s in the generated C)" >&2; exit 1; }
}
check() {   # name, want (none | some), extra program text
  { model; printf '%s\n' "$3"; } > "$tmp/$1.rb"
  n=$(ranks "$tmp/$1.rb")
  case $2 in
    none) [ "$n" -eq 0 ] || { echo "inspect-super-reach-test: FAIL ($1: $n rank fields, though nothing inspects a Model)"; exit 1; } ;;
    some) [ "$n" -gt 0 ] || { echo "inspect-super-reach-test: FAIL ($1: no rank fields, though Object#inspect may show a Model)"; exit 1; } ;;
  esac
}
check cond_unreached none 'if ENV["X"].nil?
  class Model; def inspect = "m"; end
end'
check super_unreached none 'class Model; def inspect = super; end'
check cond_inspected some 'if ENV["X"].nil?
  class Model; def inspect = "m"; end
end
p m'
check super_inspected some 'class Model; def inspect = super; end
p m'
check before_reopen some 'p m
class Model; def inspect = "m"; end'
echo "inspect-super-reach-test: ok"
