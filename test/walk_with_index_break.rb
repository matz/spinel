# A break in the block of a blockless walk's with_index leaves it with the break's value
a = [3, 1, 2]
h = {a: 1, b: 2, c: 0}
p a.sort_by.with_index { |x, i| break [x, i] if i > 1; x }
p a.sort_by.with_index(1) { |x, i| break "s#{i}" if x == 1; x }
p a.sort_by.each_with_index { |x, i| break if i == 1; x }
p a.min_by.with_index { |x, i| break [x, i] if i > 1; x }
p a.max_by.with_index(1) { |x, i| break "s#{i}" if x == 1; x }
p a.minmax_by.with_index { |x, i| break x if i == 1; x }
p a.group_by.with_index { |x, i| break [x, i] if i > 1; x }
p a.partition.with_index { |x, i| break [x, i] if i > 1; x }
p a.filter_map.with_index { |x, i| break [x, i] if i > 1; x }
p a.flat_map.with_index { |x, i| break [x, i] if i > 1; [x] }
p a.find.with_index { |x, i| break [x, i] if i > 1; false }
p [a, 1][0].sort_by.with_index { |x, i| break x if i == 1; x }
p h.sort_by.with_index { |(k, v), i| break [k, i] if v == 2; v }
p h.sort_by.with_index { |kv, i| break [kv, i] if i == 1; i }
p [[1, 2], [3, 4]].sort_by.with_index { |(x, y), i| break [x, y, i] if i == 1; x }
# a break not taken, and one of an inner loop
p a.sort_by.with_index { |x, i| break x if i == 9; x }
p a.min_by.with_index { |x, i| [1].each { |z| break z }; -i }
# a Range's walks, with a break and without
p (1..3).sort_by.with_index { |x, i| break [x, i] if i > 1; x }
p (1..).min_by.with_index { |x, i| break [x, i] if i == 4; x }
p (1..).find.with_index { |x, i| i == 4 }
p (1..3).min_by.with_index { |x, i| -i }, (1..3).minmax_by.with_index { |x, i| -i }
p (1..3).group_by.with_index(1) { |x, i| i.odd? }, (1..3).partition.with_index { |x, i| i > 0 }
p (1..3).filter_map.with_index { |x, i| x * i if i > 0 }, (1..3).flat_map.with_index { |x, i| [x] * i }
# a Hash's find asks the block
p h.find.with_index { |(k, v), i| v == 2 }, h.find.with_index { |kv, i| i == 2 }
p h.find.with_index { |(k, v), i| false }, h.find_index.with_index { |(k, v), i| v == 2 }

# The receiver is evaluated first, then the offset, each once.
def traced(name, v)
  print name, " "
  v
end
def offset
  print "off "
  1
end
p traced("recv", [3, 1, 2]).sort_by.with_index(offset) { |x, i| break [x, i] if i == 2; x }
p traced("recv", [3, 1, 2]).find.with_index(offset) { |x, i| break [x, i] if i == 2; false }
p traced("recv", [3, 1, 2]).sort_by.with_index(offset) { |x, i| x * i }
p traced("recv", { a: 3, b: 1 }).sort_by.with_index(offset) { |(k, v), i| v }
p traced("recv", { a: 3, b: 1 }).select.with_index(offset) { |(k, v), i| break [k, i] if i == 2; v }
