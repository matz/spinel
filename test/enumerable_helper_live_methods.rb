# Enumerable's methods on a class with an #each of its own call the #each that is live where they run, and nothing else
# of the program's: what CRuby keeps its answer in is no method call.

class Bag
  include Enumerable
  def initialize(*x) = @x = x
  def each
    i = 0
    while i < @x.size
      yield @x[i]
      i += 1
    end
  end
end

def all(b)
  p b.map { |v| v + 1 }, b.select { |v| v > 1 }, b.reject { |v| v > 1 }, b.sort_by { |v| -v }
  p b.sum { |v| v }, b.to_h { |v| [v, 1] }, b.uniq { |v| v % 2 }, b.each_slice(2).to_a, b.each_cons(2).to_a, b.to_a
end

# no #each yet
class Late
  include Enumerable
end
p((Late.new.map { |v| v } rescue $!.class))
p((Late.new.select { |v| v } rescue $!.class))
p((Late.new.first rescue $!.class))
p((Late.new.find { |v| v > 1 } rescue $!.class))
class Late
  def each = (yield 1; yield 2)
end
p Late.new.map { |v| v + 1 }, Late.new.select { |v| v > 1 }, Late.new.sum { |v| v },
  Late.new.first, Late.new.find { |v| v > 1 }

# an #each taken away
class Gone
  include Enumerable
  def each = (yield 1; yield 2)
end
p Gone.new.map { |v| v }
class Gone
  undef each
end
p((Gone.new.map { |v| v } rescue $!.class))

# a subclass that gets its own later
class Sub < Bag
end
s = Sub.new(1, 2)
p s.map { |v| v }, s.sum { |v| v }
class Sub
  def each = super { |v| yield v * 10 }
end
p s.map { |v| v }, s.sum { |v| v }, Bag.new(4).map { |v| v }

# a subclass whose #each goes and comes back, met through a parameter
class Base
  include Enumerable
  def each = (yield 1; yield 2)
end
class Part < Base
  undef each
end
def up(b) = b.map { |v| v + 1 }
def down(b) = b.sort_by { |v| -v }
[Base.new, Part.new].each { |b| p((up(b) rescue $!.class), (down(b) rescue $!.class)) }
class Part
  def each = (yield 7; yield 8)
end
[Base.new, Part.new].each { |b| p up(b), down(b) }

# Enumerable through a module, #each in one class and then in the one below it
module Walks
  include Enumerable
end
class A; include Walks; end
class B < A; end
p((up(A.new) rescue $!.class), (up(B.new) rescue $!.class))
class A
  def each = (yield 1)
end
p up(A.new), up(B.new)
class B
  def each = (yield 5)
end
p up(A.new), up(B.new)

# Array's own methods, redefined
b = Bag.new(3, 1, 2)
all(b)
class Array
  alias old_push <<
  def <<(x) = old_push(x * 2)
  alias old_at []
  def [](*a) = (r = old_at(*a); r.is_a?(Integer) ? r + 100 : r)
end
all(Late.new)
p b.map { |v| v }, b.sort_by { |v| -v }
a = [1]
a << 4
p a, a[0]
