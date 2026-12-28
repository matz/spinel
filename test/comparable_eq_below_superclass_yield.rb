# spinel: share
# A superclass's == that yields, which no object is of: `self == x`, `self != x`
# and `self === x` in it are Comparable's on the class below, and never run it.
class Base
  def ==(x) = yield
  def eq(x) = [self == x, self != x, self === x]
end

class Child < Base
  include Comparable
  def <=>(x) = 1
end

p Child.new.eq(1)

# one that calls a &blk, two classes up, and one from a module
class Root
  def ==(x, &blk) = blk.call(x)
end

class Middle < Root
  def eq(x) = [self == x, self != x, self === x]
end

class Leaf < Middle
  include Comparable
  def <=>(x) = x == 1 ? 0 : nil
end

p Leaf.new.eq(1), Leaf.new.eq(2), Leaf.new.eq(nil)

module Asking
  def ==(x) = yield(x)
end

class Asked < Base
  include Asking
  def eq(x) = [self == x, self != x, self === x]
end

class Halved < Asked
  include Comparable
  def <=>(x) = (x - 1) / 2.0
end

p Halved.new.eq(1), Halved.new.eq(2)

# an object of the superclass too: its own == runs, given no block
class Plain
  def ==(x) = yield
  def eq(x) = [self == x, self != x, self === x]
end

class Ordered < Plain
  include Comparable
  def <=>(x) = x == 1 ? 0 : 1
end

class Own < Plain
  def ==(x) = x == 7
end

class Super < Plain
  def ==(x)
    super { x == 3 }
  end
end

p Ordered.new.eq(1), Ordered.new.eq(2), Own.new.eq(7), Own.new.eq(8), Super.new.eq(3), Super.new.eq(4)
begin
  p Plain.new.eq(1)
rescue LocalJumpError => e
  p e.message
end

# one that yields only where a block is given, which an explicit call gives
class Choosy
  def ==(x)
    return yield(x) if block_given?
    x == 5
  end
  def eq(x) = [self == x, self != x, self === x]
  def given(x) = self.==(x) { |v| v == 1 }
end

class Settled < Choosy
  include Comparable
  def <=>(x) = x == 2 ? 0 : 1
end

p Choosy.new.eq(5), Choosy.new.eq(1), Choosy.new.given(1), Choosy.new.given(5)
p Settled.new.eq(2), Settled.new.eq(5)
p Settled.new == 2, Settled.new != 2, Settled.new === 2, [Settled.new].include?(5)

# the same by a &blk, of a class only Comparable's == is below
class Picky
  def ==(x, &blk) = blk ? blk.call(x) : x == 5
  def eq(x) = [self == x, self != x, self === x]
  def given(x) = self.==(x) { |v| v == 1 }
end

class Easy < Picky
  include Comparable
  def <=>(x) = x == 2 ? 0 : 1
end

p Picky.new.given(1), Picky.new.given(5), Picky.new.eq(5), Picky.new.eq(1), Easy.new.eq(2), Easy.new.eq(5)

# a Struct's
Pair = Struct.new(:a) do
  def ==(x) = yield(x)
  def eq(x) = [self == x, self != x, self === x]
end

class Ranked < Pair
  include Comparable
  def <=>(x) = x.is_a?(Pair) ? a <=> x.a : a <=> x
end

p Ranked.new(1).eq(Ranked.new(1)), Ranked.new(1).eq(Ranked.new(2)), Ranked.new(1).eq(1), Ranked.new(1).eq(Pair.new(1))
p [Ranked.new(1), Ranked.new(2)].index(Ranked.new(2)), Pair.new(1).==(3) { |v| v == 3 }
