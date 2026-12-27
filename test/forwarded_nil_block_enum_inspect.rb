# A blockless each_with_index, take_while or drop_while reached through a
# forwarded `&b` that is nil answers an Enumerator that inspects as the call.
def ewi(o, &b) = o.each_with_index(&b)
def tw(o, &b) = o.take_while(&b)
def dw(o, &b) = o.drop_while(&b)
p ewi("a".."c"), ewi([1, 2]), ewi(1.5..2.5)
p ewi([5, 6]).to_a, ewi("a".."b").map { |x, i| x * (i + 1) }
p tw([1, 2]), dw([1, 2])
p ewi([3, 4]) { |x, i| }
class Foo
  include Enumerable
  def each
    yield 1
    yield 2
  end

  def inspect = "#<Foo>"
end
e = ewi(Foo.new)
p e, e.to_a, e.size
