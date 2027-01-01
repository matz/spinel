# Enumerator#sum(init) { } sums the block's values onto the start value, as sum { } does onto 0.
a = [4, 5, 6]
p a.each_with_index.sum { |v, i| v * i }
p a.each_with_index.sum(0) { |v, i| v * i }
p a.each_with_index.sum(10) { |v, i| v * i }
p a.each_with_index.sum(0.0) { |v, i| v * i }
p a.each_with_index.sum(0.5) { |v, i| v / 2.0 }
p a.each_with_index.sum { |pair| pair.sum }
p a.each_with_index.sum(1) { |pair| pair.sum }
p a.each.with_index(1).sum(0.0) { |v, i| v * i }
p a.each_with_index.sum("") { |v, i| "#{v}-#{i} " }
p a.each_with_index.sum([]) { |v, i| [i, v] }
p a.each_with_index.sum(Rational(1, 2)) { |v, i| i }
p %w[a bb].each_with_index.sum(1) { |s, i| s.size + i }
p({ x: 1, y: 2 }.each_with_index.sum(3) { |(k, v), i| v * i })

# nothing to walk: the start value itself
p [].each_with_index.sum(1.5) { |v, i| i }
p [].each_with_index.sum("none") { |v, i| "x" }

# the start value as a variable, a parameter, and a call
def weighted(list, start) = list.each_with_index.sum(start) { |v, i| v * i }
p weighted(a, 100)
p weighted(a, 0.25)
p weighted([], 7)
base = 3
p a.each_with_index.sum(base) { |v, i| base += 1; v }
p base

# the start value is read once, after the receiver and before the walk
def said(x)
  puts "said #{x.inspect}"
  x
end
p said(a).each_with_index.sum(said(1)) { |v, i| puts "block #{v}"; v }
walk = Enumerator.new { |y| puts "walk"; y << 1; y << 2 }
p walk.sum(said(5)) { |v| v * 10 }

# a start value that raises leaves the Enumerator unwalked
begin
  walk.sum(Integer("no")) { |v| v }
rescue ArgumentError => e
  puts e.message
end

# break, next and a held Enumerator
p a.each_with_index.sum(0) { |v, i| break :stopped if i == 1; v }
p a.each_with_index.sum(0) { |v, i| next 100 if i == 1; v }
held = a.each_with_index
p held.sum(2) { |v, i| v + i }
p held.sum(2.5) { |v, i| v + i }

# a block handed on, and a pattern of parameters
def total(list, &blk) = list.each_with_index.sum(1, &blk)
p total(a) { |v, i| v + i }
size = [%w[a b], %w[c]].each_with_index.sum(4) { |(x, *rest), i| rest.size + i }
p size

# a start value the block's values do not add to
begin
  a.each_with_index.sum("") { |v, i| v }
rescue TypeError => e
  puts e.message
end
