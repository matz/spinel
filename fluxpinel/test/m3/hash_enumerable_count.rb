# The methods of Enumerable that take a count or a start value, on a Hash
h = { b: 2, a: 1, c: 3 }
p h.first, h.first(2), h.first(0), h.first(9)
p h.take(2), h.take(0), h.drop(1), h.drop(9)
p h.min(2), h.max(2), h.min, h.max
p h.sum([]), h.uniq
p({}.first(1), {}.take(1), {}.drop(1), {}.min(1), {}.uniq, {}.sum(0))
[-> { h.first(-1) }, -> { h.take(-1) }, -> { h.drop(-1) }, -> { h.take }, -> { h.first(1, 2) }].each do |f|
  f.call
rescue ArgumentError => e
  puts e.message
end
p h.size
[-> { h.take(1, 2) }, -> { h.drop(1, 2) }].each do |f|
  f.call
rescue ArgumentError => e
  puts e.message
end

# Count compares a single argument to each [key, value] pair.
p h.count([:b, 2]), h.count([:b, 3]), h.count(2), h.count(Array), {}.count([:b, 2])
p h.count([:b, 2]) { raise "unexpected yield" }
p h.count, h.count { |_, value| value.odd? }
p({nil => false}.freeze.count([nil, false]))
begin
  h.count([:b, 2], [:a, 1])
rescue ArgumentError => e
  puts e.message
end
