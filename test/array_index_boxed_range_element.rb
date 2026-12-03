# An index read out of an Array that holds a Range beside other kinds is a
# Range at run time, and a typed Array's [] takes it as the slice: it was
# typed an Integer (and read a[0]) when the local was only used as an
# index, and raised TypeError when it was boxed. A Range splatted into []
# or passed to a builtin Method's [] is the slice too.

a = [10, 20, 30]
w = [1..2, "s"][ARGV.size]
p a[w]

v = [1..2, 0][ARGV.size]
p v
p a[v]

def pick(*r) = [10, 20, 30][*r]
p pick(1..2)
p pick(0, 2)
p pick(1)

r = [0..1]
p a[*r]

s = ["x", "y", "z"]
k = [1..2, :k][ARGV.size]
p s[k]

p [a.method(:[])][0].call(1..2)
p [s.method(:[])][0].call(0..1)
