# A literal block given to a program's own Hash#select, Hash#reject or
# Array#map takes what the method's `&b` is called with: the builtin's
# key and value, or element, play no part.
class Hash
  def select(&b) = b ? to_a.select(&b) : :none
  def reject(&b) = b.call([:a, 1])
  def count(&b) = b.call(:k, :v, :w)
end
class Array
  def map(&b) = b.call([7, 8], 9)
end
h = { a: 1, b: 2, c: 3 }
p h.select { |pair| p pair; pair[1] < 3 }
p h.select { |k, v| v > 1 }
p h.select { |*a| p a; true }
p h.select
h.reject { |*a| p a }
h.reject { |a| p a }
h.reject { |k, v| p [k, v] }
h.reject { |k, v = 5, *r| p [k, v, r] }
h.count { |*a| p a }
h.count { |a, b| p [a, b] }
[1, 2].map { |*a| p a }
[1, 2].map { |a| p a }
[1, 2].map { |(a, b), c| p [a, b, c] }
