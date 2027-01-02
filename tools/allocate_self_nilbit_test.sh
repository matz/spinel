#!/bin/sh
# An allocate with no receiver (or self) in a class method of a class makes
# an instance of that class or a subclass: only that family's Integer ivars
# need a nil byte (class_is_allocated, allocate_self_class). An unrelated
# class keeps none. Where self may be another object (a block between the
# call and its def, an instance method, a module's), every class keeps them.
# Run from the Spinel root.
set -eu
SPINEL=${SPINEL:-bin/spinel}
mkdir -p build
tmp=$(mktemp -d build/allocate-self-nilbit.XXXXXX)
trap 'rm -rf "$tmp"' EXIT HUP INT TERM

resp() {
  cat <<'RB'
class Resp
  attr_reader :status
  def initialize = @status = 200
  def ok? = @status == 200
end
r = Resp.new
puts r.ok?, r.status + 1
RB
}
# the nil bytes in class $2's struct, from the generated C
nilbytes() {
  "$SPINEL" "$1" -c -o "$1.c" > "$1.log" 2>&1 || { tail -n 5 "$1.log" >&2; echo "allocate-self-nilbit-test: FAIL ($1 did not compile)" >&2; exit 1; }
  awk -v S="struct sp_$2_s {" 'index($0, S) == 1 { on = 1; found = 1 } on && /iv__nilb/ { n++ } on && /^\}/ { exit } END { if (!found) exit 1; print n + 0 }' "$1.c" ||
    { echo "allocate-self-nilbit-test: FAIL ($1: no struct sp_$2_s in the generated C)" >&2; exit 1; }
}
check() {   # name, class, want (none | some), program text after resp
  { resp; printf '%s\n' "$4"; } > "$tmp/$1.rb"
  n=$(nilbytes "$tmp/$1.rb" "$2")
  case $3 in
    none) [ "$n" -eq 0 ] || { echo "allocate-self-nilbit-test: FAIL ($1: $2 has a nil byte, though no allocate can make one)"; exit 1; } ;;
    some) [ "$n" -gt 0 ] || { echo "allocate-self-nilbit-test: FAIL ($1: $2 has no nil byte, though an allocate may make one)"; exit 1; } ;;
  esac
}
rec_def_self='class Rec
  attr_reader :id
  def initialize = @id = 1
  def self.blank = allocate
end
p Rec.blank.id'
check def_self Resp none "$rec_def_self"
check def_self_own Rec some "$rec_def_self"
check self_receiver Resp none 'class Rec
  attr_reader :id
  def initialize = @id = 1
  def self.blank = self.allocate
end
p Rec.blank.id'
check singleton_body Resp none 'class Rec
  attr_reader :id
  def initialize = @id = 1
  class << self
    def blank = allocate
  end
end
p Rec.blank.id'
check const_def Resp none 'class Rec
  attr_reader :id
  def initialize = @id = 1
  def Rec.blank = allocate
end
p Rec.blank.id'
check subclass_self Rec some 'class Base
  def self.blank = allocate
end
class Rec < Base
  attr_reader :id
  def initialize = @id = 1
end
p Rec.blank.id'
check subclass_copies Resp none 'class Base
  attr_reader :id
  def initialize = @id = 1
  def self.blank = allocate
end
class A < Base
  def a = 1
end
class B < Base
  def b = 2
end
p A.blank.id, B.blank.id, Base.blank.id'
check in_block Resp some 'class Rec
  def initialize = @id = 1
  def self.blank = Resp.instance_exec { allocate }
end
p Rec.blank.status'
check instance_method Resp some 'class Rec
  def blank(k) = k.instance_eval { allocate }
end
p Rec.new.blank(Resp).status'
check module_self Resp some 'module Maker
  def self.blank = allocate
end
p Maker.respond_to?(:blank)'
echo "allocate-self-nilbit-test: ok"
