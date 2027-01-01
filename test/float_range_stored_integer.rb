# spinel: int64
# A Float begin does not convert the Integer end to a Float.
n = 9007199254740993
r = 0.5..n
p r.end, r.last, r.max, r.minmax, r.inspect
p (0.5..n).end, (0.5..n).max
p (n + 1).clamp(r), 1e17.clamp(r)
p r.cover?(n), r.include?(n + 1), r.cover?(n..n)
p r.overlap?(n..n), r.overlap?((n + 1)..(n + 2))
p (0.5..(n - 1)).eql?(0.5..9007199254740992.0)
p r == (0.5..(n - 1)), r.eql?(0.5..(n - 1))
p (0.5..(n - 1)).cover?(r)
p Marshal.load(Marshal.dump(r)).end
boxed = [r, "other"][ARGV.size]
p boxed.last, boxed.cover?(n), boxed.max
p Range.new(0.5, [n, "other"][ARGV.size]).last
exclusive = 9007199254740992.0...n
p exclusive.cover?(n - 1), exclusive.cover?(9007199254740992.0), exclusive.min
begin
  p n.clamp(exclusive)
rescue ArgumentError => e
  puts e.message
end
negative = -1e17..-9007199254740993
p negative.end, negative.cover?(-9007199254740992.0)
wide = 0.5..9223372036854775807
p wide.end, wide.max, wide.cover?(9223372036854775808.0)

# A constant read has the same endpoint type as an inline expression.
LIMIT = ARGV.length + 5
c = 0.5..LIMIT
p c.end, c.last, c.max
BIG_LIMIT = ARGV.length + 9007199254740993
d = 0.5..BIG_LIMIT
p d.end, d.last, d.max

# values_at saturates the exclusive stop at the largest machine index.
top = 9223372036854775807
span = 9223372036854774784.0..top
p [42].values_at(span).size
p [42].values_at((top - 2)..top), [42].values_at(top..top)
p [42].values_at((top - 2)...top), [42].values_at((top - 2)..(top - 1))
key = [span, "other"][ARGV.size]
p [42].values_at(key).size
arr = [[42], "other"][ARGV.size]
p arr.values_at(span).size
last_pair = (top - 2)..top
Point = Struct.new(:x)
p Point.new(4).values_at(last_pair)
p Point.new(4).values_at(9223372036854775805..9223372036854775807)
p /./.match("x").values_at(last_pair)
begin
  p [42].values_at(-2..top)
rescue RangeError => e
  p e.message
end

# A range too large for the result fails before filling it with nil.
huge = 0.5..top
begin
  p [42].values_at(huge).size
rescue IndexError => e
  p e.message
end
begin
  p arr.values_at(huge).size
rescue IndexError => e
  p e.message
end
