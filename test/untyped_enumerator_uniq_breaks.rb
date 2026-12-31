# uniq with a block that leaves, over each kind of Enumerator that turns out endless, and a Lazy's own
stepped = [(1..).step(2), 3][ARGV.size]
chained = [Enumerator::Chain.new([7], 1..), 3][ARGV.size]
[stepped, chained, [8, 8].each, [9, 9], (1..).each].each do |e|
  p e.uniq { |v| break v }
  n = 0
  p e.uniq { |v| (n += 1) > 1 ? (break [v, n]) : v }
end
[(1..).lazy, [9]].each { |e| p e.uniq { |v| v % 3 }.first(1) }
[[3, 4, 3].each, (1..5).step(2), Enumerator::Chain.new([7], [7, 8])].each { |e| p e.uniq { |v| v == 100 ? (break :left) : v } }
