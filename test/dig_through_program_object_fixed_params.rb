# A dig walk that lands part way on a program object calls its #dig with the
# keys left however the method takes them: required and optional parameters
# (an optional the walk does not give takes its default), a rest after them,
# and a count the method cannot take is an ArgumentError.

class Box
  def initialize(h) = @h = h
  def dig(key, *rest) = rest.empty? ? @h[key] : [key, rest]
end

class Two
  def dig(a, b = :dflt) = [a, b]
end

class Offset
  def dig(n) = n + 100
end

h = {b: Box.new({x: 1}), t: Two.new, o: Offset.new}
p h.dig(:b, :x)
p h.dig(:b, :x, :y, :z)
p h.dig(:t, 1)
p h.dig(:t, 1, "two")
begin
  h.dig(:t, 1, 2, 3)
rescue ArgumentError => e
  p e.message
end
p h.dig(:o, 5)
begin
  h.dig(:o, 5, 6)
rescue ArgumentError => e
  p e.message
end
p [Two.new].dig(0, :k)
p [[Offset.new]].dig(0, 0, 1)

# direct calls of the same methods
p Two.new.dig(3)
p Offset.new.dig(1)
p Box.new({q: 2}).dig(:q)

o = Object.new
def o.dig(first, second = nil) = {first: first, second: second}
p({o: o}.dig(:o, :a))
p({o: o}.dig(:o, :a, :b))
