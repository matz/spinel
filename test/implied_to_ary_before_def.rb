# A multiple assignment, a block's parameters and an implicit rest call
# to_ary only where the object has one: before a later def they leave the
# object whole, after it they take it apart.
class Pair
end
class Sub < Pair
end

def split(o)
  a, b = o
  [a.class, b]
end
def pairs(xs) = xs.map { |a, b| [a.class, b] }
def firsts(xs) = xs.map { |a,| a.class }
def nested(o)
  x, (y, z) = 1, o
  [x, y.class, z]
end
def twice(o, q)
  a, b = o
  c, d = q
  [a.class, b, c.class, d]
end
def run_all(label)
  xs = [Pair.new, nil, [1, 2], Sub.new]
  p [label, split(Pair.new), split(Sub.new), split(nil)]
  p [label, pairs(xs)]
  p [label, firsts(xs)]
  p [label, nested(Pair.new), twice(Pair.new, Sub.new)]
end

run_all(:before)
class Pair
  def to_ary = [:l, :r]
end
run_all(:after)
class Sub
  def to_ary = nil
end
run_all(:nil_sub)
