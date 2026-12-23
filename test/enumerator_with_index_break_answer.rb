# with_index on an Enumerator held in a local, with a block that can break,
# answers what the Enumerator's own method answers with the block.
h = %w[a b].collect
p(h.with_index(1) { |x, i| break "s" if ARGV.size > 99; "#{x}#{i}" })
h3 = %w[a b].select
p(h3.with_index(1) { |x, i| break "s" if ARGV.size > 99; i > 1 })
e = [3, 4].each
p(e.with_index { |x, i| break 0 if x > 9; x })
g = Enumerator.new { |y| y << 1; y << 2; :done }
p(g.with_index(5) { |x, i| break 0 if x > 9; x })
l = Enumerator.new { |y| n = 0; loop { y << (n += 1) } }
p(l.with_index { |x, i| break [x, i] if x > 3 })
