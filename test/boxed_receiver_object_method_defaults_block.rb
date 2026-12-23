# A boxed receiver runs a method of Object's given a block and no arguments,
# with its optional, rest and keyword parameters at their defaults.
class Object
  def opt(n = 2, m = n + 1, &b)
    yield n
    yield m
  end
  def rest(*r, &b) = b.call(r)
  def key(k: 4, **o, &b) = b.call([k, o])
  def both(n = "a" + "b", *r, k: 1, &b)
    yield [n, r, k]
  end
end
class Page
  def go(o)
    seen = []
    r = o.opt { |x| seen << x; x * 10 }
    p seen, r
    p o.rest { |x| x.size }, o.key { |x| x }, o.both { |x| x }
    p o.opt { |x| break [:left, x] }
    pass(o) { |x| x + 0.5 }
  end
  def pass(o, &blk) = p(o.opt(&blk))
end
class Own
  def opt(n = 7, &b) = [yield(n), :own]
end
def try(o) = Page.new.go(o)
try(Page.new)
try(Own.new)
try(3)
try("s")
try(nil)
try([1, 2])
