# A splat of an instance of a Hash subclass calls the to_a it defines, a private one too; an Array subclass's is not asked.
class H < Hash
  def to_a = [[:z, 0]]
end
h = H.new
h[:a] = 1
p [*h], [1, *h]
def f(*a) = a
p f(*h)
x, *y = *h
p x, y
v = [h, {b: 1}]
p v.map { |q| [*q] }, v.map { |q| f(*q) }
case 1 when *h then p 1 else p 2 end
class A < Array
  def to_a = [9]
end
a = A.new([1]); p [*a], f(*a), [a].map { |q| [*q] }
class K < Hash
  def to_a = nil
end
p [*K.new]
class L < Hash
  def to_a = 3
end
begin; p [*L.new]; rescue TypeError => e; puts e.message; end
class M < Hash
  private def to_a = [5]
end
p [*M.new]
class N < Hash
  def each = yield(1)
end
n = N.new; n[:q] = 1
p [*n]
