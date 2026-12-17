# An Array literal or an Array.new block of `k.new`, where the Class
# value k holds one class.
class P; end
class Q
  attr_reader :x
  def initialize(x) = @x = x
end
def f(k) = [k.new]
p f(P)[0].class
def g(k) = Array.new(2) { k.new }
p g(P).map(&:class)
def h(k) = [k.new(1), k.new(2)]
p h(Q).map(&:x)
def i(k) = Array.new(3) { |j| k.new(j) }
p i(Q).map(&:x)
def j1 = [(k = P; k = nil if ARGV.size > 99; k).new]
p j1[0].class
def j2
  k = (P if ARGV.size < 99)
  [k.new]
end
p j2[0].class
class Pegs
  def initialize(k) = @pegs = Array.new(3) { |i| k.new(i) }
  def xs = @pegs.map(&:x)
end
p Pegs.new(Q).xs
class R
  attr_reader :x
  def initialize(x) = @x = x
end
def r(k) = Array.new(2) { |j| k.new(j * 10) }
p r(R).map(&:x)
