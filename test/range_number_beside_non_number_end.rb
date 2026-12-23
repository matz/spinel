# A Range of a number and an end that is no number -- an Array, a Hash, a
# Time decided at run time, or a String -- is CRuby's "bad value for range".
# Spinel read the boxed end as 0 (0..5) and the String one as a conversion.
a = [[1], 1].first
p((Range.new(a, 5) rescue $!.message))
p((Range.new(5, a) rescue $!.message))
p((Range.new(1, "x") rescue $!.message))
p((Range.new(:a, 2) rescue $!.message))
p((Range.new(1, [2]) rescue $!.message))
p(((1..{a: 1}) rescue $!.message))
p((Range.new(1, true) rescue $!.message))
t = [Time.at(0), 1].first
p((Range.new(t, 5) rescue $!.message))
h = [{a: 1}, 1].first
p((Range.new(1, h) rescue $!.message))
p((Range.new(a, [nil, 1].first)))
p Range.new(1, [3, 1].first), Range.new([nil, 1].first, 2)
p Range.new("a", "c").to_a, Range.new(1, 3.5)
