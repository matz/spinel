# The Enumerators over a Range of Strings held in a value that may be nil
# have no size, as Range#size is nil for such a Range; their members are
# still walked.

r = ('a'..'z')
q = r
q = nil if ARGV.size > 99
p q.reverse_each.size
p q.each.size
p q.each_slice(2).size
p q.each_cons(2).size
p q.each_with_index.size
p q.map.size
p q.select.size
p q.each_entry.size
p q.step(2).size
p q.each.with_index.size
p q.each_with_object([]).size
p q.size
p q.count
p q.to_a.size
p q.each.to_a.size
p q.reverse_each.first(2)
p q.each.next
p q.each_with_index.to_a.last
p r.each.each_with_object([]).size
p q.each.each_with_object([]).size
p q.each_with_object([]).to_a.size

# an Integer Range keeps its count
w = (1..4)
w = nil if ARGV.size > 99
p w.each.size, w.reverse_each.size, w.each_slice(3).size, w.map.size

# an endless one
e = ('a'..)
ee = e
ee = nil if ARGV.size > 99
p e.each.size, ee.each.size
