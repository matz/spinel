# A block pass to a filter on a boxed receiver that is an instance of a Hash
# subclass: a subclass with its own keep_if, delete_if or select takes the
# block as passed, with the three values its method yields, and a subclass
# that leaves the filters to Hash has the key and the value.
class Own < Hash
  def keep_if
    yield 1, 2, 3
    self
  end

  def delete_if
    yield 4, 5, 6
    :own
  end

  def select
    yield 7, 8, 9
    self
  end
end

class Plain < Hash; end

def kp(o, &b) = o.keep_if(&b)
def dl(o, &b) = o.delete_if(&b)
def sl(o, &b) = o.select!(&b)
def rj(o, &b) = o.reject(&b)
def se(o, &b) = o.select(&b)
def mk(k)
  h = k.new
  h[:a] = 3
  h[:b] = 4
  h
end
o = [mk(Own), 1][0]
p kp(o) { |a, b, c| p [a, b, c]; false }
p dl(o) { |a, b, c| p [a, b, c]; true }
p sl(o) { |k, w| w != 3 }, o
l = lambda { |a, b, c| p [a, b, c]; true }
p se(o, &l), se(o) { |a, b, c| p [a, b, c] }
q = [mk(Plain), 1][0]
p se(q) { |k, w| w == 4 }
p kp(q) { |k, w| w != 3 }, q.class
p rj(q) { |k, w| k == :b }, q
p dl(q) { |k, w| k == :b }, sl(q) { |k, w| true }
[[7, 3], { c: 3, d: 4 }].each { |v| p kp(v) { |*a| a.last != 3 } }
