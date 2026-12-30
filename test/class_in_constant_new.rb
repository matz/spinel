# `new` through a constant that holds a class only the run knows: one written
# under a path, by `||=` or by a multiple assignment. The arguments reach the
# initialize as those of a class in a variable do.
class Sym
  def initialize(a = :none, b = 2, *r, **o) = @a = [a, b, r, o]
  def show = @a
end
class One
  def initialize(a = :none) = @a = a
  def show = @a
end
class Kid < One; end
module Held; end
Held::Sym = ::Sym
Held::One = ::One
Held::Kid = ::Kid
S ||= Sym
O, K = One, Kid

p Held::Sym.new(1).show, Held::Sym.new.show, Held::Sym.new("s", nil, 3, k: 4).show
p S.new(1.5).show, S.new(*[1, "b", 3]).show
p Held::One.new(1).show, Held::One.new.show, Held::One.new([2]).show
p O.new("o").show, K.new(nil).show, Held::Kid.new({ a: 1 }).show, Held::Kid.new(1).class
P = Struct.new(:x, :y)
Held::P = P
Q ||= P
p Held::P.new(1, "b"), Q.new(nil, 2.5).y
begin
  Held::One.new(1, 2)
rescue ArgumentError => e
  puts e.message
end
