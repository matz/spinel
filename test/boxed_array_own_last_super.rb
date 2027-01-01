# A super with nothing above it raises on a boxed Array as on a typed one.
def t = (yield rescue $!.class)
class Array
  def last(*) = [:sup, super]
  def first(*) = super
  def sum(*) = [:sup, super]
end
class Hash; def min = [:hash, super]; end
x = [[1, 2], nil][0]
p t { x.last }, t { [1, 2].last }, t { x.first }, t { x.sum }, t { [1, 2].sum }
h = [{ a: 1 }, nil][0]
p t { h.min }, t { { a: 1 }.min }, t { h.max }
