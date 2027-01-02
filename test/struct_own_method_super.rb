# `super` in a method that overrides one of Struct's own (values_at, dig,
# deconstruct_keys, hash), with the arguments as given, changed or spread,
# and in one that overrides a member's reader named as a builtin method is.
Base = Struct.new(:a, :b)
def t = (yield rescue "#{$!.class}: #{$!.message}")
class Plain < Base
  def values_at(*a) = super
  def dig(*a) = super
  def deconstruct_keys(k) = super
  def hash = super
end
x = Plain.new([1, {c: 3}], 2)
p x.values_at(0, 1), x.values_at, x.values_at(-1), t { x.values_at(5) }, x.dig(:a), x.dig(:a, 1, :c), x.dig(0, 0), t { x.dig }, x.deconstruct_keys([:a]), x.deconstruct_keys(nil), x.deconstruct_keys([:q])
p x.hash == x.dup.hash, x.hash.class, x.hash == Plain.new(1, 2).hash

class Changed < Base
  def values_at(i, j) = super(j, i)
  def dig(k, *r) = super(k.to_sym, *r)
  def deconstruct_keys(k)
    h = super
    h.merge(z: 1)
  end
  def hash = super ^ 1
end
x = Changed.new([1, 7], 2)
p x.values_at(0, 1), x.dig("a", 1), x.dig("b")
case x
in {a:, z:} then p a, z
end
h = {x => 1}
p h[x]

Pair = Data.define(:a, :b) do
  def hash = super
  def deconstruct_keys(k) = super
end
d = Pair.new(1, 2)
p d.hash == Pair.new(1, 2).hash, d.deconstruct_keys([:b])

Block = Struct.new(:a, :b) do
  def values_at(*) = super
  def dig(*a) = super(*a)
  def hash = [super, 1].hash
end
k = Block.new(5, {q: [8, 9]})
p k.values_at(1, 0), k.dig(:b, :q, 1), k.hash == Block.new(5, {q: [8, 9]}).hash

module Marks
  def dig(*a) = [:m, super]
  def values_at(*a) = [:m, super]
end
class Marked < Base
  prepend Marks
end
p Marked.new(1, 2).dig(:a), Marked.new(1, 2).values_at(0)

class Members < Struct.new(:size, :hash, :dig, :values_at, :zip, :select)
  def size = super
  def hash = super
  def dig = super
  def values_at = super
  def zip = super
end
e = Members.new(1, 2, 3, 4, 5, 6)
p e.size, e.hash, e.dig, e.values_at, e.zip, e.select
Counted = Struct.new(:count, :min, :hash)
class F < Counted
  def count = super + 1
  def min = [super]
  def hash = super
end
f = F.new(1, 2, 3)
p f.count, f.min, f.hash
G = Struct.new(:a, :sum) do
  def sum = super
end
p((G.new(1, 2).sum))
