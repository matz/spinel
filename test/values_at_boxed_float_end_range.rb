# values_at with a Range of a Float end, in a value of more than one type:
# the end truncates to an Integer and keeps its exclusivity.
r = (1...2.5)
r = nil if ARGV.size > 99
p [10, 20, 30, 40, 50].values_at(r)
q = [(1...2.5), 1][0]
p [10, 20, 30, 40, 50].values_at(q, 0)
r2 = (1..2.5)
r2 = nil if ARGV.size > 99
p [10, 20, 30, 40, 50].values_at(r2)
r3 = (-4...-1.5)
r3 = nil if ARGV.size > 99
p [10, 20, 30, 40, 50].values_at(r3)
s = [1.5, 2][0]
p %w[a b c].values_at(s)
