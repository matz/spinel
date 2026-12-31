require_relative "aryeach"
a = [1, 2, 3]
seen = []
result = AryEach.iterate(a) do |v|
  seen << v
  a << 4 if v == 1
end
p seen, result.equal?(a)
p AryEach.iterate(a) { |v| break v * 10 if v == 2 }
p AryEach.iterate(a).class
p AryEach.contains([1, "a", nil], "a"), AryEach.contains([1, 2.0], 2), AryEach.contains([1], nil)
class Match
  def ==(other) = other == 5
end
p AryEach.contains([Match.new], 5)
