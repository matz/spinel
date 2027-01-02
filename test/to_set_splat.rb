# to_set handed a splat that holds nothing, with no other to_set in the program
class A
  include Enumerable
  def each
    yield 3
    yield 1
    yield 3
    self
  end
end
def conv(e, *a) = e.to_set(*a)
def blk(e, *a, &b) = e.to_set(*a, &b)
p conv(A.new), conv([2, 2]), conv({1 => 2}), conv(1..3)
p blk(A.new) { |x| x * 2 }
p A.new.to_set(*[])
