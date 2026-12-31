require_relative "aryends"
a = [1, nil, :last]
p AryEnds.shift(a), a
item = [42]
p AryEnds.unshift(a, item).equal?(a), a
p AryEnds.shift(a).equal?(item)
p AryEnds.clear(a).equal?(a), a, AryEnds.shift(a)
AryEnds.unshift(a, false)
p a
begin
  AryEnds.shift([].freeze)
rescue FrozenError => e
  p e.class
end
begin
  AryEnds.unshift(a.freeze, 0)
rescue FrozenError => e
  p e.class
end
begin
  AryEnds.clear(a)
rescue FrozenError => e
  p e.class
end
