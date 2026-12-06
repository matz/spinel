# spinel: int64
# A blockless step on a value whose kind is known only at run time (a number
# or a Range read out of an Array, an Integer sum that may leave the word)
# answers the Enumerator::ArithmeticSequence too.
n = ARGV.size
vals = [1, 1.5, (1..10), (1.0..2.0), 2**70]
a = vals[0].step(10 + n, 3)
p a.class, a, a.to_a, a.size, a.last
b = vals[1].step(3 + n)
p b, b.to_a
c = vals[2].step(4)
p c, c.to_a, c.begin, c.end, c.exclude_end?
d = vals[3].step(0.5)
p d, d.to_a
g = vals[2] % 3
p g, g.to_a
i = vals[0].step
p i.class, i, i.first(3)
j = vals[2].step
p j, j.first(2), j.size
top = 2**70 + 4
k = vals[4].step(top, 2)
p k, k.to_a, k.size

lo = -5000000000000000000 - n
hi = 5000000000000000000 + n
s = lo.step(hi, 3)
p s.size, s.first(2), s.last
w = 9223372036854775800.step(9223372036854775807, 3)
p w.to_a, w.size, w.last

# the values alone: the Array, as before
p vals[0].step(10 + n, 3).to_a, vals[2].step(4).map { |x| x + 1 }
