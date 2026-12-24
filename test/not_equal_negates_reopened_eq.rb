# `!=` negates the `==` a program gives Array, Hash, Time, Range or Object.
class Time
  def ==(o) = o.to_i > 0
end
class Range
  def ==(o) = true
end
class Array
  def ==(o) = o.size > 1
end
a, b = Time.at(0), Time.at(1)
p a == b, a != b, b == a, b != a
p (1..2) == (3..4), (1..2) != (3..4)
p [1] == [2], [1] != [2], [1] != [2, 3]
v = [a, 1][0]
p v == b, v != b
w = [[1], 1][0]
p w == [2], w != [2]
class Hash
  def ==(o) = size > 0
end
h = {a: 1}
p h != {}, {} != h
i = 0
i += 1 while i != 3
p i, 3&.!=(3), [1, 2, 3].select { _1 != 2 }
