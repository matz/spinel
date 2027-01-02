# spinel: share
# A superclass's == that yields, in a program that compares nothing boxed: the
# run time's compare, which `self == x` becomes for the class below that is
# Comparable, is all that may call it, on an object of the superclass.
class Base
  def ==(x) = yield
  def eq(x) = [self == x, self != x, self === x]
end

class Child < Base
  include Comparable
  def <=>(x) = 1
end

p Child.new.eq(1)
begin
  p Base.new.eq(1)
rescue LocalJumpError => e
  p e.message
end

# no object is of the superclass
class Root
  def ==(x, &blk) = blk.call(x)
  def eq(x) = [self == x, self != x, self === x]
end

class Leaf < Root
  include Comparable
  def <=>(x) = 0
end

p Leaf.new.eq(1)

# the == is of a class above the one that compares itself
class Top
  def ==(x) = yield
end

class Middle < Top
  def eq(x) = [self == x, self != x, self === x]
end

class Under < Middle
  include Comparable
  def <=>(x) = 0
end

p Under.new.eq(1)
begin
  p Middle.new.eq(1)
rescue LocalJumpError => e
  p e.message
end

# and of one between it and the class that is Comparable
class Open
  def eq(x) = [self == x, self != x, self === x]
end

class Yielding < Open
  def ==(x) = yield
end

class Ranked < Yielding
  include Comparable
  def <=>(x) = 1
end

p Ranked.new.eq(1)
begin
  p Yielding.new.eq(1)
rescue LocalJumpError => e
  p e.message
end

# a Struct's, and a Data's
Pair = Struct.new(:a) do
  def ==(x) = yield ? true : false
  def eq(x) = [self == x, self != x, self === x]
end

class Ordered < Pair
  include Comparable
  def <=>(x, by = 1) = by
end

Point = Data.define(:a) do
  def ==(x) = yield
  def eq(x) = [self == x, self != x, self === x]
end

class Origin < Point
  include Comparable
  def <=>(x) = 0
end

p Ordered.new(1).eq(1), Origin.new(1).eq(1)
begin
  p Pair.new(1).eq(1)
rescue LocalJumpError => e
  p e.message
end
