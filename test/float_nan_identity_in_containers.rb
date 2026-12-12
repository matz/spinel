# The same NaN is found in a mixed Array as in a Float Array, though it is
# not == to itself: CRuby's lookups ask identity first
x = Float::NAN
p [x].include?(x), [1, x].index(x), [x].count(x)
p [1, x].include?(x), [1, x].count(x), [1, x].rindex(x), [1, x, 2].delete(x)
p [x, 1.5].index(x), [x, 1.5].rindex(x), [x, 1.5].delete(x), [x, 1.5].count(x)
h = { 1 => x, 2 => :a }
p h.value?(x), h.key(x), h.rassoc(x), [[1, x]].rassoc(x)
p({ [1, x] => 2 }[[1, x]])
# Float#==, #eql?, #<=> and #=== themselves still answer as for a NaN
p x == x, x.eql?(x), x <=> x, x === x
p [x] <=> [x], [1, x] <=> [1, x], [1, x].grep(x)
v = [1, x].last
p(case v when x then :hit else :miss end)
