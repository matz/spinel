# each_with_index with a block on a blockless walk that answers by its
# block's values (map, select, sort_by, ...) is that Enumerator's
# with_index(0): the walk takes the [item, index] pair, chained or held.
a = [3, 1, 2]
p a.map.each_with_index { |x, i| x + i }
p a.collect.each_with_index { |x, i| x + i }
p a.select.each_with_index { |x, i| i > 0 }
p a.filter.each_with_index { |x, i| i > 0 }
p a.reject.each_with_index { |x, i| i > 0 }
p a.filter_map.each_with_index { |x, i| x * i if i > 0 }
p a.flat_map.each_with_index { |x, i| [x, i] }
p a.sort_by.each_with_index { |x, i| -i }
p a.min_by.each_with_index { |x, i| -i }
p a.group_by.each_with_index { |x, i| i.odd? }
p a.partition.each_with_index { |x, i| i.odd? }
p a.find_index.each_with_index { |x, i| i == 2 }
p (1..3).map.each_with_index { |x, i| x + i }
p({ a: 1, b: 2 }.map.each_with_index { |(k, v), i| [k, v + i] })

me = [1, 2, 3].map.each_with_index
p me.each { |x, i| x + i }
mr = (1..3).map.each_with_index
p mr.each { |x, i| x * i }
ms = [5, 6, 7].select.each_with_index
p ms.each { |x, i| i.even? }
