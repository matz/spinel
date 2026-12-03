# each_with_index with a block on a Range's blockless each, chained: it
# walks the Enumerator and answers what its each answers, the Range.
p (1..3).each.each_with_index { }
p (1..3).each.each_with_index { |x, i| }.class
n = 0
(1..3).each.each_with_index { |x, i| n += x * i }
p n
p [1, 2].each.each_with_index { }
p (1..3).each.each_with_index.to_a
r = []
(1..).each.each_with_index { |x, i| break if i > 2; r << x }
p r
p 3.times.each.each_with_index { }
p (1...4).each.each_with_index.map { |x, i| x * i }
q = (1..3).each
p q.each_with_index { }
