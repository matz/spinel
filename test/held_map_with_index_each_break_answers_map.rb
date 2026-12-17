# `each` with a block that may break, on a held map.with_index Enumerator,
# answers the mapped Array, also where the program holds a Range's
# each_entry Enumerator (which loads the walk helpers).
ee = (1..3).each_entry
am = [1, 2, 3].map.with_index(1)
p am.each { |x, i| break "e" if ARGV.size > 99; x * i }
p am.each { |x, i| break [x, i] if i == 2; x * i }
sm = [1, 2, 3].select.with_index
p sm.each { |x, i| break "e" if ARGV.size > 99; i.odd? }
ew = [4, 5, 6].each.with_index(1)
p ew.each { |x, i| break "e" if ARGV.size > 99; x * i }
p ew.each { |x, i| break x * i if i == 2 }
mi = [1, 2].map.each_with_index
p mi.each { |x, i| break "e" if ARGV.size > 99; x + i }
p ee.to_a
