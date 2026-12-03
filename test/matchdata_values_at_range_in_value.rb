# MatchData#values_at with a Range held in a value of more than one type
# (one that may be nil, an element read out of an Array) selects the run
# of groups the Range covers, as a Range literal does.
m = /(...)(...)/.match("foobar")
r = 1..2
q = r
q = nil if ARGV.size > 99
p m.values_at(q)
p m.values_at([1..2][0])
p m.values_at([0..][0], [..-2][0], [1...2][0])
p m.values_at([2..5][0])
p m.values_at(q, 0, [-1..][0])
p((m.values_at([-11..1][0]) rescue [$!.class, $!.message]))

# a boxed index is still one group, and a boxed name one by name
n = /(?<a>x)(?<b>y)?/.match("x")
p n.values_at([1, :b][0], [:a, 1][0], ["b", 1][0])
p((n.values_at([nil, 1][0]) rescue $!.class))

# a MatchData read out of a container takes a Range the same way
bm = [m, nil][0]
p bm.values_at(q, [0..0][0])
