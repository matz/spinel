def c(*e) = [1].chain(*e)
p c.to_a
p c([2], [3]).to_a
ops = [[2], [3]]
p [1].chain(*ops).to_a
p [1].chain(*ops).class
p [1].chain(*ops).size
p [1, 2].chain([3], *[[4]]).to_a
p [1].chain(*ops, 6..7).to_a
p (1..2).chain(*ops).to_a
p({a: 1}.chain(*ops).to_a)
holder = [[7, 8]]
p holder[0].chain(*ops).map { |v| v + 1 }
p [1].chain(*[]).to_a
p [1].each.chain(*ops).to_a

# The operands are taken at the call, their contents as the chain runs.
a = [[2], [3]]
e = [1].chain(*a)
a << [4]
a[0] << 9
p e.to_a, e
class Walk
  include Enumerable
  def each = yield(7)
end
w = [Walk.new]
p [].chain(*w).size, [1].chain(*w).to_a, [1].chain(*w).first(2)
r = [(2..3), {a: 1}, [5].cycle]
c = [0].chain(*r)
p c.first(8), c.size
# A splat of an Array literal keeps the earlier route, a lazy operand included.
p [1].chain(*[[2].each, [3].lazy]).to_a
