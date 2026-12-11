# each_slice, each_cons, cycle and each_entry over an [element, index]
# Enumerator chained straight on (each_with_index, each.with_index,
# map.with_index, each_index) regroup the pairs, as through a local
p %w[a b c].each_with_index.each_slice(2).to_a
p %w[a b c].each_with_index.each_cons(2).to_a
p %w[a b].each_with_index.cycle.first(3)
p %w[a b c].each_with_index.cycle(2).to_a
p %w[a b c].each_with_index.each_entry.to_a
p %w[a b c].each_with_index.reverse_each.to_a
p %w[a b a].each_with_index.uniq
p %w[a b c].each_with_index.each_slice(2) { |x| p x }
p %w[a b c].each_with_index.each_cons(2) { |x| p x }
p [3, 1].each.with_index.each_slice(1).to_a
p [3, 1].each.with_index(1).each_cons(2).to_a
p [3, 1].map.with_index.cycle.first(3)
p [3, 1].each_index.each_slice(1).to_a
p [1.5, 2.5].each_with_index.each_slice(1).map { |s| s }
p %w[a b c].each_with_index.each_slice(2).map { |s| s.size }
e = %w[a b c].each_with_index
p e.each_slice(2).to_a
