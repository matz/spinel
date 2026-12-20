# Enumerator#each with a block runs the method the Enumerator came from and
# answers what it answers: over a Range's each, each_with_index or
# each_entry that is the Range, not its elements.
p((1..3).each_with_index.each { |a, i| })
p((1..3).each.each { |a| })
p((1..3).each_entry.each { |a| })
p((1..3).reverse_each.each { |a| })
p((1...4).each_with_index.each { |a, i| })
r = 2..4
p r.each_with_index.each { |a, i| }
p r.each.each { }
out = []
y = (1..3).each_with_index.each { |a, i| out << a * i }
p y, out
p((1..3).map.each { |a| a * 2 })
p((1..3).each_with_index.map { |a, i| a * i })
p((1..3).each.map { |a| a + 1 })
e = (1..3).each
p e.each { |a| }
p e.next
p [1, 2].each_with_index.each { |a, i| }
