# to_h with a block on a boxed Struct or Data walks its members, also where
# another class of the program has a to_h of its own.
Pair = Struct.new(:a, :b)
Point = Data.define(:x, :y)
Tagged = Struct.new(:t) do
  def to_h
    { tagged: yield(:t, t) }
  end
end
class Own
  def to_h
    { own: yield(:own, 1) }
  end
end

def pairs(v)
  v.to_h { |k, x| [k.to_s, x] }
end

[{ q: 1 }, [[1, 2]], Pair.new(3, 4), Point.new(x: 5, y: 6), Tagged.new(7), Own.new].each do |v|
  p pairs(v)
  p(v.to_h { |k| [k, k] }) unless v.is_a?(Array)
end
p [nil, Own.new][0].to_h { |k, v| [k, v] }
begin
  pairs([Pair.new(1, 2), 5][1])
rescue NoMethodError => e
  puts e.message
end
begin
  [Pair.new(1, 2), Own.new][0].to_h { |k, v| k }
rescue TypeError => e
  puts e.message
end
