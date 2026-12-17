# find, detect and take_while on an Enumerator pull its items one at a time
# and bound two of the block's parameters: a third was nil, and an optional,
# a rest or a post was read as a plain one.
rows = [[0, 0, 4], [2, 0, 4], [5, 1, 9]]
p rows.reverse_each.find { |l, _, e| l < 5 && e < 9 }
p rows.each.find { |a, b, c| c == 9 }
p rows.each.detect { |a, b, c| a + b + c == 6 }
p rows.each.find { |a, b, c, d| d.nil? && c == 9 }
p rows.each.find { |a, b, c; t| t = c; t == 9 }
en = rows.each
p en.find { |a, _, c| c > 4 }
p [[1, "a", 4], [2, "b", 5]].each.find { |n, s, k| s == "b" && k == 5 }

p rows.each.find { |a, k = 5, c| c == 9 && k == 1 }
p rows.each.find { |a, *r| r == [1, 9] }
p rows.each.find { |*r| r == [[2, 0, 4]] }
p rows.each.find { |a, *, z| z == 9 }
p rows.each.find { |a, (b, c), d| [b, c, d] == [1, nil, 9] }
p rows.each.find { |a, k: 3| k == 3 && a == [0, 0, 4] }
p [1, 2, 3].each.find { |a, b, c| a == 2 && b.nil? && c.nil? }
p [1, 2, 3].each.find { |a, b = 7| a == 2 && b == 7 }

p rows.each.take_while { |a, b, c| c < 9 }
p rows.each.take_while { |a, b = 1, c| c < 9 }
p rows.each_with_index.take_while { |row, i| i < 1 }
p rows.each_with_index.find { |(a, b, c), i| c == 4 && i == 1 }

# a step that yields several values: find's block takes them as one Array
gen = Enumerator.new { |y| y.yield 1, 2, 3; y.yield 4, 5, 6; loop { y << 0 } }
p gen.find { |a, b, c| c == 6 }
p gen.find { |a| a == [4, 5, 6] }
p gen.find { |a, *r| r == [5, 6] }
p gen.find { |*r| r.size == 1 }
p gen.take_while { |a, b, c| c.to_i > 0 }
p gen.take_while { |a| a > 0 }
