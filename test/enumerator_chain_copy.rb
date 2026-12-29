# each on a copy of an Enumerator::Chain answers the copy
c = [1].chain([2])
d = c.dup
p d.each { }.equal?(d), d.each { }.equal?(c), c.each { }.equal?(c)
e = c.clone
p e.each { }.equal?(e)
p c.each_entry { }.equal?(c)
f = [c.dup, 1][0]
p f.each { }.equal?(f)
g = (c + [3])
h = g.dup
p h.each { }.equal?(h), h.to_a, h.inspect
p d.inspect, d.size
k = [1].each + [2]
l = k.dup
p l.each { }.equal?(l)
# a chain with a lazy operand
lc = [1].chain([2, 3].lazy.map { |x| x * 2 })
p lc.to_a, lc.dup.to_a, lc.clone.to_a
ld = Enumerator::Chain.new([1], [2, 3].lazy.map { |x| x * 2 })
p ld.to_a, ld.dup.to_a, ld.clone.to_a
lb = [lc.dup, 1][0]
p lb.to_a
le = [1].chain([2]).dup
p le.to_a, le.dup.dup.to_a, le.size
