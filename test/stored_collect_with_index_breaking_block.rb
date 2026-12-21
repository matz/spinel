h = %w[a b].collect
p(h.with_index(1) { |x, i| break "s" if ARGV.size > 99; "#{x}#{i}" })
p(h.with_index(1) { |x, i| break "s" if i == 2; "#{x}#{i}" })
s = [1, 2, 3].select
p(s.with_index { |x, i| break :none if x > 5; i.even? })
e = [4, 5].each
p(e.with_index(10) { |x, i| break [x, i] if x == 5 })
g = Enumerator.new { |y| n = 0; loop { y << n; n += 1 } }
p(g.with_index(1) { |x, i| break [x, i] if i == 3 })
def other_scope_collect
  cyc = [1].collect
  cyc.size
end
cyc = [1, 2].cycle
p(cyc.with_index { |x, i| break x * 10 + i if i > 2 })
