# inject and reduce with an initial value on a.each.with_index, a.map.with_index
# where a may be an Array or nil, fold the [element, index] pairs.
a = ARGV.empty? ? [1, 2, 3] : nil
p a.each.with_index.inject(0) { |acc, (v, j)| acc + v + j }
p a.each.with_index(1).inject(0) { |acc, (v, j)| acc + v * j }
p a.map.with_index(1).reduce(0) { |acc, (v, j)| acc + v * j }
p a.each.with_index.reduce(10) { |acc, pair| acc + pair[0] }
p a.each.with_index.inject(:+)
b = [4, 5]
p b.each.with_index.inject(0) { |acc, (v, j)| acc + v + j }
