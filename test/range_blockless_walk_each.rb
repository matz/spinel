# A Range's blockless filter_map, partition, min_by and the like run with the block their each is given, as an Array's do.
def t(n)
  puts "#{n}: #{yield.inspect}"
rescue => e
  puts "#{n}: #{e.class}: #{e.message}"
end
t(1) { (1..4).filter_map.each { |x| x * 2 if x > 2 } }
r = 1..4
t(2) { r.filter_map.each { |x| x * 2 if x > 2 } }
e = r.filter_map
t(3) { e.each { |x| x * 2 if x > 2 } }
t(4) { r.group_by.each { |x| x.odd? } }
t(5) { r.partition.each { |x| x.odd? } }
t(6) { r.min_by.each { |x| -x } }
t(7) { r.minmax_by.each { |x| -x } }
t(8) { r.flat_map.each { |x| [x, x] } }
t(9) { r.filter_map.with_index { |x, i| x * i if i > 1 } }
t(10) { r.partition.with_index { |x, i| i > 1 } }
t(11) { r.min_by.with_index { |x, i| -i } }
t(12) { ("a".."c").filter_map.each { |x| x if x > "a" } }
t(13) { ("a".."c").partition.each { |x| x > "a" } }
t(14) { { a: 1, b: 2 }.filter_map.each { |k, v| k if v > 1 } }
t(16) { r.each.filter_map.each { |x| x if x > 1 } }
t(17) { (1..).filter_map.each { |x| break x if x > 3 } }
t(18) { r.sum { |x| x } + r.filter_map.each { |x| x }.size }
t(19) { r.take_while.each { |x| x < 3 } }
t(20) { r.drop_while.each { |x| x < 3 } }
t(21) { r.find_all.each { |x| x < 3 } }
t(22) { r.partition.inspect }
t(23) { r.partition.to_a }
t(24) { r.min_by(2).each { |x| -x } }
