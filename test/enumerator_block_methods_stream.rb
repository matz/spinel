# The block methods of an Enumerator that give the block its turn between
# the generator's steps: any?, all?, none? and one? stop at the step that
# settles them, and count, flat_map, partition, group_by, min_by, max_by,
# minmax_by, drop_while and filter_map leave through a `break` in the block,
# so an endless generator answers.
gen = Enumerator.new { |y| 4.times { |i| puts "gen #{i}"; y << i } }
p gen.any? { |v| puts "blk #{v}"; v == 2 }
p gen.all? { |v| v < 2 }
p gen.none? { |v| v == 9 }
p gen.one? { |v| v == 3 }
p gen.one? { |v| v < 2 }
p gen.flat_map { |v| puts "blk #{v}"; [v, v] }
p gen.count { |v| puts "blk #{v}"; v.odd? }
p gen.partition { |v| puts "blk #{v}"; v.odd? }
p gen.group_by { |v| puts "blk #{v}"; v.odd? }
p gen.min_by { |v| puts "blk #{v}"; -v }
p gen.max_by { |v| puts "blk #{v}"; -v }
p gen.minmax_by { |v| puts "blk #{v}"; -v }
p gen.drop_while { |v| puts "blk #{v}"; v < 2 }
p gen.filter_map { |v| puts "blk #{v}"; v * 2 if v.odd? }

inf = Enumerator.new { |y| i = 0; loop { y << i; i += 1 } }
p inf.any? { |v| v > 100 }, inf.all? { |v| v < 100 }, inf.none? { |v| v == 50 }, inf.one? { |v| v % 7 == 6 }
p inf.flat_map { |v| break v if v > 2; [v] }
p inf.collect_concat { |v| break v if v > 2; [v] }
p inf.count { |v| break v if v > 2 }
p inf.min_by { |v| break v if v > 2; v }
p inf.max_by { |v| break v if v > 2; v }
p inf.group_by { |v| break v if v > 2; v }
p inf.partition { |v| break v if v > 2 }
p inf.sum { |v| break v if v > 2; v }
p inf.sum(10) { |v| break v if v > 2; v }
p inf.find_all { |v| break v if v > 2 }
p inf.filter_map { |v| break v if v > 2 }
p inf.drop_while { |v| break v if v > 2; true }

# a step of several values, of one Array, of nil and of no value
steps = Enumerator.new { |y| y.yield 1, 2; y << [3, 4]; y << nil; y.yield }
p steps.any? { |a| p a; false }
p steps.all? { |a| p a; true }
p steps.none? { |a| p a; false }
p steps.one? { |a| p a; false }
p steps.any? { |a, b| b == 4 }, steps.all? { |a, b| a.nil? || b }, steps.none? { |a, b| b == 2 }
p steps.any? { false }, steps.all? { true }
p steps.count { |a| p a; true }
p steps.count { |a, b| b }
p steps.flat_map { |a| [a] }
p steps.flat_map { |a, b| [b, a] }
p steps.partition { |a| a }
p steps.partition { |a, b| b }
p steps.group_by { |a| a.class }
p steps.min_by { |a| a.to_s }, steps.max_by { |a, b| b.to_i }, steps.minmax_by { |a| a.to_s }
p steps.drop_while { |a| a }
p steps.filter_map { |a| a }, steps.filter_map { |a, b| b }

# the Enumerators a block-less call answers
slices = [1, 2, 3, 4].each_slice(2)
p slices.any? { |a| a.sum > 5 }, slices.all? { |a| a.size == 2 }, slices.none? { |a| a.empty? }, slices.one? { |a| a[0] == 1 }
p slices.flat_map { |a| a }, slices.count { |a| a.sum > 3 }, slices.partition { |a| a[0] == 1 }, slices.group_by { |a| a.size }
p slices.min_by { |a| -a[0] }, slices.max_by { |a, b| b }, slices.drop_while { |a| a[0] == 1 }, slices.filter_map { |a, b| b }
items = [1, 2, 3].each
p items.any? { |v| v > 2 }, items.all? { |v| v > 2 }, items.none? { |v| v > 5 }, items.one? { |v| v > 2 }
chars = "abc".each_char
p chars.any? { |ch| ch == "b" }, chars.all? { |ch| ch < "d" }, chars.count { |ch| ch > "a" }
indexed = [4, 5].each_with_index
p indexed.any? { |v, i| i == 1 && v == 5 }, indexed.all? { |v, i| v > i }, indexed.none? { |v, i| v == i }
p indexed.any? { |a| p a; false }
p indexed.flat_map { |v, i| [i, v] }, indexed.count { |v, i| i == 1 }, indexed.partition { |v, i| i == 1 }
p indexed.group_by { |v, i| i }, indexed.min_by { |v, i| -i }, indexed.max_by { |v| v[0] }
p indexed.drop_while { |v, i| i == 0 }, indexed.filter_map { |v, i| v if i == 1 }
turns = 3.times
p turns.any? { |i| i == 2 }, turns.one? { |i| i.zero? }, turns.count { |i| i > 0 }
pairs = { a: 1, b: 2 }.each
p pairs.any? { |k, v| v == 2 }, pairs.all? { |k, v| k.is_a?(Symbol) }, pairs.all? { |a| p a; true }
p pairs.flat_map { |k, v| [k, v] }, pairs.count { |k, v| v == 2 }, pairs.partition { |k, v| v == 2 }
p pairs.group_by { |k, v| v.odd? }, pairs.min_by { |k, v| -v }, pairs.max_by { |kv| kv[1] }
p pairs.drop_while { |k, v| v == 1 }, pairs.filter_map { |k, v| k if v == 2 }

none = Enumerator.new { |y| }
p none.any? { true }, none.all? { false }, none.none? { true }, none.one? { true }
p none.flat_map { |v| v }, none.count { true }, none.partition { true }, none.group_by { 1 }
p none.min_by { 1 }, none.max_by { 1 }, none.minmax_by { 1 }, none.drop_while { true }, none.filter_map { 1 }
p none.sum { |v| break 1; v }

def any_one?(e) = e.any? { |v| v == 1 }
p any_one?(steps), any_one?(items), any_one?(inf)
quiet = Enumerator.new { |y| y << 3 << 1 << 2 << 3 }
p quiet.any?(&:zero?), quiet.all?(&:positive?), quiet.none?(&:odd?), quiet.one?(&:even?)
