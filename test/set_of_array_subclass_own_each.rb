# A Set made from an Array subclass's instance, or joined with one, takes the Array's own elements; the operations that
# only look at the operand walk the each the class defines.
class A < Array
  def each
    yield 9
    self
  end
end
a = A.new([1, 2])
p a.to_set, Set.new(a), Set.new(a) { |x| x * 2 }, Set[1].merge(a), (Set[1, 5] | a), (Set[1, 5] & a), (Set[1, 5] - a), (Set[1, 5] ^ a)
p Set[1, 5].disjoint?(a), Set[1, 5].intersect?(a), Set[1].add(7).subtract(a)
v = [a, [3]][ARGV.size]
p v.to_set, Set.new(v), Set[1].merge(v)
class H < Hash
  def each
    yield [:z, 1]
    self
  end
end
h = H.new; h[:a] = 1
p h.to_set, Set.new(h), Set[1].merge(h)
