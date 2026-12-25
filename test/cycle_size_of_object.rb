# A blockless cycle on an object of the program asks the object's own size
# when its size is, times the count.
class Sized
  include Enumerable
  def initialize; @n = 2; end
  def each; yield 1; yield 2; end
  def size; puts "size"; @n; end
  def grow; @n = 7; self; end
end
s = Sized.new
e = s.cycle
f = s.cycle(2)
s.grow
p e.size, f.size, s.cycle(-1).size
p e.first(3), f.to_a

class NoSize; include Enumerable; def each; yield 5; end; end
class WithSize < NoSize; def size = 5; end
def twice(o) = o.cycle(2).size
p NoSize.new.cycle.size, twice(NoSize.new), twice(WithSize.new)

class Zero; include Enumerable; def each; yield 5; end; def size = 0; end
class NilSize; include Enumerable; def each; yield 5; end; def size = nil; end
class Private; include Enumerable; def each; yield 5; end; private def size = 3; end
class Attr; include Enumerable; attr_accessor :size; def each; yield 5; end; end
p Zero.new.cycle.size, NilSize.new.cycle.size, Private.new.cycle(2).size
a = Attr.new
g = a.cycle(2)
p g.size
a.size = 6
p g.size

# self, a super, and a count that may be nil
class Inside
  include Enumerable
  def each; yield 3; end
  def size = 4
  def endless = cycle.size
  def counted(n) = cycle(n).size
end
p Inside.new.endless, Inside.new.counted(3), Inside.new.counted(nil)
class Super; include Enumerable; def each; yield 3; end; def size = 6; def cycle(n = nil) = super; end
p Super.new.cycle.size, Super.new.cycle(2).size

S = Struct.new(:a, :b)
p S.new(1, 2).cycle.size, S.new(1, 2).cycle(3).size

class NoEnumerable; def each; yield 1; end; def size = 3; end
begin
  NoEnumerable.new.cycle
rescue NoMethodError => x
  puts x.class
end
