# A blockless each_slice or each_cons over a program class's own each, a
# Range subclass's among them, shows the object and the call as CRuby's does.
class R < Range
  def each
    yield 10
    yield 20
    yield 30
  end
end
class Bag
  include Enumerable
  def each
    yield 1
    yield 2
    yield 3
  end
  def inspect = "#<Bag>"
  def slices = each_slice(2)
end
r = R.new(1, 3)
e = r.each_slice(2)
p e, e.to_a
p r.each_cons(2), r.each_cons(2).to_a
p r.each_with_index
b = Bag.new
p b.each_slice(2), b.each_slice(2).to_a
p b.each_cons(2).to_a, b.each_cons(2)
p b.slices
@b = b
p @b.each_slice(3)
p r.each_slice(2).next
