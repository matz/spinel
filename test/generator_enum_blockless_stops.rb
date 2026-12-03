$c = 0
e = Enumerator.new { |y| $c = 1; y << 5; $c = 2; y << 6; $c = 3; y << 7 }
p [:entry, e.each_entry.first, $c]
p [:entry2, e.each_entry.first(2), $c]
p [:slice, e.each_slice(1).first, $c]
p [:cons, e.each_cons(2).first, $c]
p [:with_index, e.with_index.first, $c]
p [:with_index1, e.with_index(1).first, $c]
p [:ewi, e.each_with_index.first, $c]
p [:ewo, e.each_with_object([]).first, $c]
p [:wo, e.with_object([]).first, $c]
p [:cycle, e.cycle.first, $c]
p [:cycle3, e.cycle.first(4), $c]
p [:reverse_each, e.reverse_each.first, $c]
p [:entry_a, e.each_entry.to_a]
p [:ewo_a, e.each_with_object(:o).to_a]
p [:wo_a, e.with_object(:o).to_a]
p [:ewo_map, e.each_with_object(10).map { |x, m| x + m }]
p [:entry_size, e.each_entry.size]

m = Enumerator.new { |y| $c = 10; y.yield 1, 2; $c = 11; y.yield 3, 4; $c = 12 }
p [:mentry, m.each_entry.first, $c]
p [:mentry_a, m.each_entry.to_a]
p [:mewo, m.each_with_object(:o).first, $c]
p [:mewo_a, m.each_with_object(:o).to_a]
p [:mwi, m.with_index.first, $c]

f = Enumerator.new { |y| i = 0; loop { y << (i += 1) } }
p [:fentry, f.each_entry.first(3)]
p [:fcycle, f.cycle.first(2)]
p [:fewo, f.each_with_object(:x).first(2)]
p [:fwo, f.with_object(:x).first(2)]
p [:fentry_sel, f.each_entry.lazy.select(&:even?).first(2)]

a = [1, 2, 3].each
p [:aentry, a.each_entry.to_a, a.each_entry.first]
p [:aewo, a.each_with_object([]).to_a]
p [:awo, a.with_object(:k).first(2)]
p [:acycle, a.cycle.first(5)]
h = { a: 1, b: 2 }.each
p [:hentry, h.each_entry.to_a]
p [:hewo, h.each_with_object(0).to_a]
