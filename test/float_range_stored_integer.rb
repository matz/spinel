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
