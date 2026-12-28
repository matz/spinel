# min(n) { } and max(n) { }: which of the elements the block calls equal are taken, their order, and the pairs the block
# is given are those of CRuby's selection.
ROWS = [[2, 1], [1, 2], [2, 3], [1, 4], [0, 5], [1, 6], [2, 7], [0, 8], [1, 9], [0, 10], [2, 11]]
$log = []
def cmp(x, y) = ($log << [x[1], y[1]]; x[0] <=> y[0])
def show(r)
  p r, $log.size, $log
  $log = []
end
[1, 2, 3, 10, 11, 12].each do |n|
  show(ROWS.min(n) { |x, y| cmp(x, y) })
  show(ROWS.max(n) { |x, y| cmp(x, y) })
end
def low(a, n, &b) = a.min(n, &b)
def high(a, *n, &b) = a.max(*n, &b)
show(low(ROWS, 2) { |x, y| cmp(x, y) })
show(high(ROWS, 2) { |x, y| cmp(x, y) })
show(high(ROWS) { |x, y| cmp(x, y) })
p low([3, 1, 2], 2), high([3, 1, 2])

P = Struct.new(:n, :i)
people = [2, 1, 2, 1, 0, 0, 1].each_with_index.map { |n, i| P.new(n, i) }
p people.min(3) { |x, y| x.n <=> y.n }.map(&:i), people.max(3) { |x, y| x.n <=> y.n }.map(&:i)
p(%w[bb a cc d eee f gg].min(3) { |x, y| x.size <=> y.size })
p(%w[bb a cc d eee f gg].max(3) { |x, y| x.size <=> y.size })
p({ a: 2, b: 1, c: 2, d: 1 }.max(3) { |x, y| x[1] <=> y[1] })
p((1..20).min(4) { |x, y| x % 3 <=> y % 3 }, (1..20).max(4) { |x, y| x % 3 <=> y % 3 })
p([2.5, 1.0, 2.5, 0.5].max(3) { |x, y| x <=> y }, [nil, 3, nil, 1].min(2) { |x, y| (x || 9) <=> (y || 9) })
a = (1..200).map { |i| (i * 37) % 101 }
k = 0
p(a.min(5) { |x, y| k += 1; x % 7 <=> y % 7 }, k)
p(a.max(5) { |x, y| k += 1; x % 7 <=> y % 7 }, k)

# A count that is no count is refused before the block runs.
[-1, 2 ** 70, -1.5].each do |n|
  a.min(n) { |x, y| puts "called"; 0 }
rescue ArgumentError, RangeError => e
  p e.class, e.message
end
p([3, 1, 2].min(2.7) { |x, y| x <=> y }, [3, 1, 2].max(0) { raise }, [].max(2) { raise })

# A break's value is the call's, as it is.
p([3, 1].max(1) { break :done }, [3, 1].min(1) { break })
p([3, 1, 2].max(2) { |x, y| break [x, y] })
p([3, 1, 2].min(2) { |x, y| break 1, 2 if y == 2 || x == 2; x <=> y })
p([3, 1, 2].max(2) { |x, y| while true do break end; x <=> y })
