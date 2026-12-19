# `def m(...) = super(...)` (and an initialize's, and a `new(...)` forward)
# into a yielding parent, called with keywords: the parent sees them, so
# a keyword it does not take raises ArgumentError and a default holds.
class P
  def yk(a, z: 0) = yield(a + z)
  def plain(a) = yield(a)
end
class R < P
  def yk(...) = super(...)
  def plain(...) = super(...)
end
p R.new.yk(1, z: 3) { |x| x + 1 }
p R.new.yk(1) { |x| x + 1 }
p((R.new.yk(1, q: 3) { |x| x } rescue $!))
p((R.new.yk(1) rescue $!.class))
p R.new.plain(4) { |x| x * 3 }
p((R.new.plain(4, k: 1) { |x| x } rescue $!))
class Q
  attr_reader :v
  def initialize(a, b: 2)
    @v = yield(a, b)
  end
end
class Q2 < Q
  def initialize(...) = super(...)
end
p Q2.new(1, b: 5) { |a, b| a + b }.v
p Q2.new(1) { |a, b| a * b }.v
def wrap(...) = Q.new(...)
p wrap(3, b: 4) { |a, b| a - b }.v
