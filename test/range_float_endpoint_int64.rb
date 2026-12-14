# spinel: int64
# 64-bit Float-end Range edge cases: INT64_MIN lower bound and large finite ends.
def min_lower
  puts :min_lower
  -9223372036854775808
end

p (min_lower..-1.0e20).end
p (min_lower..-1.0e20).last
empty = (min_lower..-1.0e20)
p empty.to_a, empty.include?(-9223372036854775808), empty.exclude_end?
seen = []
empty.each { |x| seen << x }
for x in empty
  seen << x
end
p seen, empty.size, empty.min(2), empty.max(2), empty.reduce(0) { |a, x| a + x }, empty.map {}
p (-9223372036854775808).clamp(-9223372036854775808..-9.21e18)

Box = Struct.new(:a)
big_r = (9210000000000000000..9.21e18)
p [10].values_at(big_r)
p Box.new(10).values_at(big_r)
max_r = (0..9223372036854775807)
p(begin; Box.new(10).values_at(max_r); rescue IndexError => e; e.class; end)
max_end_r = (9223372036854775807..9223372036854775807)
p Box.new(10).values_at(max_end_r)
max_prev_r = (9223372036854775806..9223372036854775807)
p Box.new(10).values_at(max_prev_r)
