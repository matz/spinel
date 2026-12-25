# The same walks over a Range or an Enumerator, without a break.
r = (1..3)
p r.min_by.with_index { |x, i| -x }
p r.max_by.with_index(1) { |x, i| -x * i }
p r.minmax_by.with_index { |x, i| -x }
p r.group_by.with_index { |x, i| i.even? }
p r.partition.with_index(2) { |x, i| i == 3 }
p r.flat_map.with_index { |x, i| [x, i] }
p r.collect_concat.with_index { |x, i| i }
p r.filter_map.with_index { |x, i| x if i > 0 }
p r.find.with_index { |x, i| i == 1 }
p r.detect.with_index { |x, i| i == 9 }
p r.find_index.with_index { |x, i| i == 1 }
p r.group_by.each_with_index { |x, i| i }
p (1..).find.with_index { |x, i| x * i > 10 }
p (1..).find_index.with_index { |x, i| i == 3 }
p ("a".."c").max_by.with_index { |x, i| -i }
p (3..1).min_by.with_index { |x, i| i }

e = [3, 1].each
p e.min_by.with_index { |x, i| x }
p e.max_by.with_index { |x, i| x }
p e.group_by.with_index { |x, i| i }
p e.partition.with_index { |x, i| i > 0 }
p e.flat_map.with_index(5) { |x, i| [x, i] }
p e.filter_map.with_index { |x, i| x if i > 0 }
p e.find.with_index { |x, i| i == 1 }
p 3.times.min_by.with_index { |x, i| -i }
p "ab".each_char.group_by.with_index { |x, i| i }
p [1, 2, 3, 4].each_slice(2).max_by.with_index { |x, i| i }
p [1, 2, 3].each_cons(2).find.with_index { |(a, b), i| i == 1 }
p({ a: 1 }.each.group_by.with_index { |x, i| i })
p Enumerator.new { |y| y << 5; y.yield(6, 7) }.min_by.with_index { |x, i| -i }
p Enumerator.new { |y| n = 0; loop { y << (n += 1) } }.find.with_index { |x, i| i == 4 }

# sort_by's block with one parameter or none gets the element, not the pair.
a = [3, 1, 2]
h = { a: 2, b: 1 }
p a.sort_by.with_index { |x| -x }
p a.sort_by.with_index { -_1 }
p a.sort_by.with_index(1) { |x| break x if x == 1; x }
p a.sort_by.with_index { break "no parameter" }
p h.sort_by.with_index { |x| x[1] }
p h.sort_by.with_index { |(k, v)| v }
p a.sort_by.with_index(nil) { |x, i| i.even? ? x : 9 }
p a.sort_by.each_with_index { |x, i| i > 1 ? 0 : x }
p a.sort_by.each_with_index { |x| break x if x < 3; x }
p [3, 1].each.min_by.with_index { |x, i| break [x, i] if i > 0; x }

# An offset that is no number raises even where no index is read, and only the
# call after `&.` skips a nil.
def maybe(f) = f ? [3, 1, 2] : nil
def raises
  yield
rescue TypeError, NoMethodError => e
  e.class
end
p raises { a.sort_by.with_index("x") { |x| x } }
p raises { a.sort_by.with_index(1.5) { |x| -x } }
p raises { maybe(false)&.sort_by.with_index { |x| x } }
p raises { maybe(false)&.min_by.with_index { |x, i| x } }
p maybe(false)&.sort_by&.with_index { |x| x }
p maybe(true)&.sort_by.with_index { |x| -x }
# With both calls `&.`, a nil receiver skips the offset too.
class ToInt
  def to_int = 1
end
def offset = (puts "offset"; 0)
p maybe(false)&.sort_by&.with_index(offset) { |x| x }
p maybe(false)&.sort_by&.with_index("x") { |x| x }
p maybe(false)&.min_by&.with_index(offset) { |x, i| x }
p maybe(true)&.sort_by&.with_index(offset) { |x| -x }
p a.sort_by.with_index(ToInt.new) { |x| x }
p raises { maybe(false)&.sort_by.with_index("x") { |x| x } }
p raises { maybe(true)&.sort_by.with_index("x") { |x| x } }
p a.sort_by.with_index([nil, 1].first) { |x| x }
def never = raise("offset evaluated")
p raises { maybe(false).sort_by.with_index(never) { |x| x } }
p raises { maybe(false).sort_by.with_index(never) { |x, i| x } }
p raises { maybe(false).sort_by.with_index(never) { |x, i| break i if i > 0; x } }
p maybe(false)&.sort_by&.with_index(never) { |x, i| x }
p maybe(true)&.sort_by&.with_index(offset) { |x, i| -i }
