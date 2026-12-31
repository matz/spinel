# A blockless map, select or reject answers an Enumerator over the elements: a call on it with a block of its own walks them.
a = [4, 5, 6]
p a.map.sum { |v| v * 2 }
p a.map.sum(0.5) { |v| v }
p a.collect.count { |v| v > 4 }
p a.select.inject { |x, y| x + y }
p a.filter.reduce(2) { |x, y| x * y }
p a.find_all.any? { |v| v > 5 }
p a.reject.all? { |v| v > 5 }
p a.map.none? { |v| v > 6 }
p a.select.one? { |v| v > 5 }
p a.map.to_h { |v| [v, v.to_s] }
p a.map.uniq { |v| v % 2 }
p a.map.min { |x, y| y <=> x }
p a.map.max { |x, y| y <=> x }
p a.map.minmax { |x, y| y <=> x }
p a.select.minmax_by { |v| -v }
p a.select.sort { |x, y| y <=> x }
p a.reject.take_while { |v| v < 6 }
p a.reject.drop_while { |v| v < 6 }
p a.map.find_index { |v| v == 5 }
p a.map.chunk_while { |x, y| y == x + 1 }.to_a
p a.map.slice_when { |x, y| y > 5 }.to_a
a.map.reverse_each { |v| p v }
a.map.each_slice(2) { |v| p v }
a.map.each_cons(2) { |v| p v }
p a.map.zip([1, 2, 3]) { |x, y| p x * y }
p a.map.cycle(2) { |v| print v, " " }

p %w[a bb ccc].map.sum { |s| s.size }
p %w[a bb ccc].map.sum("") { |s| s.upcase }
p [1.5, 2.5].select.sum { |v| v }
p [[1, 2], [3, 4]].map.sum { |x, y| x * y }
p [].map.sum { |v| v }
p [1, "two", nil].reject.count { |v| v }

# the forms that hand the block to the method the Enumerator came from
p a.map.with_index { |v, i| v * i }
p a.select.with_index { |v, i| i > 0 }
p a.map.each { |v| v + 1 }
p a.reject.each_with_index { |v, i| i == 1 }
p a.map.with_object([]) { |v, acc| acc << v }

e = a.map
p e.sum { |v| v }
p a.map.each_with_index.sum { |v, i| v * i }
p(a.map.sum { |v| break :stopped if v == 5; v })

# a held one, whose walk has no value of its own to answer
p e.all? { |v| v > 3 }
p e.any? { |v| v > 9 }
p e.none? { |v| v > 9 }
p e.one? { |v| v > 5 }
p e.find { |v| v > 9 }
p e.include?(9)
p e.take_while { |v| v < 9 }
p e.find_index { |v| v == 9 }
p e.first(5)
s = a.select
p s.all? { |v| v > 3 }
p s.find { |v| v > 9 }
