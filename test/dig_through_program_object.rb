# A dig that lands on a program object whose class defines #dig hands it the
# keys left and answers what it does; one without #dig is a TypeError.

class Point
  def dig(*keys) = keys
end
class Plain; end
S = Struct.new(:a)

h = {pt: Point.new, pl: Plain.new, s: S.new(Point.new), n: nil}
p h.dig(:pt, :x)
p h.dig(:pt, :x, :y)
p h.dig(:s, :a, :z)
p h.dig(:n, :q)
p [Point.new].dig(0, 1, 2)
p [[Point.new]].dig(0, 0, :k)
p S.new(nil).dig(:a, :b)
p S.new(Point.new).dig(:a, 7)
begin
  h.dig(:pl, :x)
rescue TypeError => e
  p e.message
end

o = Object.new
def o.dig(*args) = {dug: args}
p({d: o}.dig(:d, :foo, :bar))

boxed = [h, 1][0]
p boxed.dig(:pt, :q)
p Point.new.dig(1, 2)
