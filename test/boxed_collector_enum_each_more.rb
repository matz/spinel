# each with a block on more blockless collectors' Enumerators held in a
# boxed slot (flat_map, filter_map, group_by, partition, each_with_object,
# find, detect, min_by, max_by, minmax_by, rindex): each answers what the
# collector answers with that block, as for a typed one.
e = [1, 2, 3].flat_map
e = :sym if ARGV.size > 99
p e.each { |x| [x, -x] }
e = [1, 2, 3].collect_concat
e = :sym if ARGV.size > 99
p e.each { |x| x.odd? ? [x, [x]] : x }
e = [1, nil, 3].filter_map
e = :sym if ARGV.size > 99
p e.each { |x| x && x * 2 }
e = [1, 2, 3].group_by
e = :sym if ARGV.size > 99
p e.each { |x| x.odd? }
e = [1, 2, 3].partition
e = :sym if ARGV.size > 99
p e.each { |x| x.odd? }
e = [1, 2, 3].each_with_object([])
e = :sym if ARGV.size > 99
p e.each { |x, acc| acc << x * 2 }
e = [1, 2, 3].find
e = :sym if ARGV.size > 99
p e.each { |x| x > 1 }
e = [1, 2, 3].detect
e = :sym if ARGV.size > 99
p e.each { |x| x > 5 }
e = %w[bb a ccc].min_by
e = :sym if ARGV.size > 99
p e.each { |x| x.size }
e = %w[bb a ccc].max_by
e = :sym if ARGV.size > 99
p e.each { |x| x.size }
e = [1, 2, 3, 4].minmax_by
e = :sym if ARGV.size > 99
p e
p e.each { |x| x % 3 }
e = [1, 2, 3, 2].rindex
e = :sym if ARGV.size > 99
p e.each { |x| x == 2 }
# a Hash's and a Range's
h = {a: 1, b: 2}.flat_map
h = :sym if ARGV.size > 99
p h.each { |k, v| [k, v] }
h = {a: 1, b: 2}.group_by
h = :sym if ARGV.size > 99
p h.each { |k, v| v.odd? }
h = {a: 1, b: 2}.find
h = :sym if ARGV.size > 99
p h.each { |k, v| v > 1 }
h = {a: 1, b: 2}.min_by
h = :sym if ARGV.size > 99
p h.each { |k, v| -v }
h = {a: 1, b: 2}.each_with_object({})
h = :sym if ARGV.size > 99
p h.each { |(k, v), acc| acc[v] = k }
r = (1..4).partition
r = :sym if ARGV.size > 99
p r.each { |x| x.even? }
r = (1..4).each_with_object([])
r = :sym if ARGV.size > 99
p r.each { |x, acc| acc.unshift(x) }
# empty sources
p [].minmax_by.each { |x| x }
z = [].minmax_by
z = :sym if ARGV.size > 99
p z.each { |x| x }
z = [].group_by
z = :sym if ARGV.size > 99
p z.each { |x| x }
# a captured local written by the block
n = 0
f = [3, 4].filter_map
f = :sym if ARGV.size > 99
p f.each { |x| n += x; x.even? && x }
p n
# break out of the block
b = [1, 2, 3].flat_map
b = :sym if ARGV.size > 99
p b.each { |x| break x * 100 if x == 2; [x] }
b = [1, 2, 3].group_by
b = :sym if ARGV.size > 99
p b.each { |x| break :out if x == 3; x }
b = [1, 2, 3].each_with_object([])
b = :sym if ARGV.size > 99
p b.each { |x, acc| break acc if x == 2; acc << x }
