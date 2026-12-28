# A method that changes its Array parameter in place, reached by a name too
# (`method`, `send`) or given an Array the caller did not make: the caller's
# Array takes the change, whatever its elements are typed as.
class Holder
  def initialize(a) = @a = a
  attr_reader :a
end
def fill2(a, x) = (a << x; a.sort!; a.size)
def outer(a) = (fill2(a, 3); inner(a))
def inner(a) = (b = a; b.push(4); b)
def swap(a, i, j)
  a[i], a[j] = a[j], a[i]
  a
end
def sort_all(a) = (a.sort!; nil)

v = 9
h = Holder.new([v, 1])
p fill2(h.a, 5), h.a
q = [1, 2]
p outer(q), q
z = [v]
p outer(z), z
p method(:fill2).call(z, 1), z
r = [v, 2, 3]
swap(r, 0, 2)
p r
p send(:swap, r, 0, 1), r
s = %w[b a]
sort_all(s)
p s, method(:sort_all).arity
sort_all(r)
p r
