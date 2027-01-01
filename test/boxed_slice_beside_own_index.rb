# slice of an Array subclass that writes its own [] is Array#slice, which does not ask it.
class A < Array
  def [](i) = "own"
end
a = A.new([1, 2])
x = [a, [3]]
p x.map { |q| q[0] }, x.map { |q| q.slice(0) }
