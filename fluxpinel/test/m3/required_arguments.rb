def pair(a, b)
  [a, b]
end

def repeated(_x, _x)
  _x
end

def unpack((a, b), c)
  [a, b, c]
end

p pair(1, b: 2)
p repeated(:first, :second)
p unpack([1, 2], 3)
p [[1, 2], [3]].map { |a, b| pair(a, b) }
p [1, 2].map.with_index { |v, i| pair(i, v) }
p ->(x) { x }.call(a: 1)
begin
  pair(1)
rescue ArgumentError => e
  p e.message
end
