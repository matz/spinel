# puts of an Array and Array#join, where the program reopens a builtin's
# to_s, convert each element through the reopening, as CRuby's do.
class Integer; def to_s(*) = "I"; end
class Float; def to_s = "F"; end
class Symbol; def to_s = "S"; end
class NilClass; def to_s = "N"; end
class TrueClass; def to_s = "T"; end
class Range; def to_s = "R"; end
puts [1, 2]
p [1, 2].join(","), [1, 2] * "-", [1.5].join, [:a, :b].join("+")
puts [1.5, 2.5], [:x]
puts [[1, 2], [3]]
p [[1, 2], [3]].join(",")
puts [nil, 1]
p [nil, 1].join("/")
puts [true, false]
p [true, false].join
puts [1..2, 3..4]
p [1..2].join
$stdout.puts [1, 2]
a = []
a << 4
a[3] = 5
puts a
p a.join(",")
p [1, "s"].join(",")
p ["s", "t"].join
x = [[1, 2], "a"][ARGV.size]
puts x
p x.join("-")
w = [[[1, 2], [3.5]], 0][ARGV.size]
puts w
p w.join(",")
