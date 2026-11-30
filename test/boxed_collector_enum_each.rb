# each with a block on a blockless collector's Enumerator (map, select,
# reject, sort_by, index) held in a boxed slot: each answers what the
# collector answers with that block, as for a typed one.
e = [1, 2, 3].map
e = :sym if ARGV.size > 99
p e.each { |x| x * 2 }
i = [1, 2, 3].index
i = :sym if ARGV.size > 99
p i.each { |x| x == 2 }
s = [3, 1, 2].select
s = :sym if ARGV.size > 99
p s.each { |x| x.odd? }
r = [3, 1, 2].reject
r = :sym if ARGV.size > 99
p r.each { |x| x.odd? }
sb = %w[ccc a bb].sort_by
sb = :sym if ARGV.size > 99
p sb.each { |x| x.size }
# a captured local written by the block, read after the walk
total = 0
m = [1, 2, 3].map
m = :sym if ARGV.size > 99
p m.each { |x| total += x; x + 1 }
p total
# a Hash's collector
h = {a: 1, b: 2}.map
h = :sym if ARGV.size > 99
p h.each { |k, v| [k, v * 10] }
hs = {a: 1, b: 2}.select
hs = :sym if ARGV.size > 99
p hs.each { |k, v| v > 1 }
# a statement each, and a plain Array in the slot
st = [1, 2].map
st = :sym if ARGV.size > 99
st.each { |x| print x, "\n" }
a = [[4, 5], 7][ARGV.size]
p a.each { |x| x }
# break out of the block
b = [1, 2, 3].map
b = :sym if ARGV.size > 99
p b.each { |x| break x * 100 if x == 2; x }
