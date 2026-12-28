# A boxed `each(&:start)` beside a class of the program's own each, where the
# elements may be Thread: the block's arm for Thread (Thread.start with no
# block, CRuby's ThreadError) ran its arguments first and left their binding
# behind, so the split's receiver stayed bound to the walk's own temp and the
# walk read an uninitialized value ("undefined method 'each' for an instance
# of Integer"). Minitest's CompositeReporter#start is this shape.
class Rep
  def initialize(n) = @n = n
  def start = puts("start #{@n}")
end

class Pairs
  def each
    yield 1, 2
  end
end

class Comp
  def initialize(r) = @r = r
  def start = @r.each(&:start)
end

p Comp.new([Rep.new(1), Rep.new(2), Thread].first(2)).start.size
Comp.new(Pairs.new).start if ARGV.size > 3
