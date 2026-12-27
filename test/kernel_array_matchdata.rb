# Kernel#Array of a MatchData is its captures, as its to_a lists them.
m = "ab".match(/(a)(b)/)
p Array(m).size
p Array(m)
p [*m]
a, b = *m
p a, b
x = [m, 1][ARGV.size]
p Array(x), [*x]
n = "zz".match(/(a)/)
p Array(n), [*n]
y = "ab".match(/b/)
p Array(y)
z = [n, 1][ARGV.size]
p Array(z), [*z]
def f(v) = Array(v)
p f(m)
c, d = *x
p c, d
p [0, *m, 9]
def g(*a) = a
p g(*m)
p Array(m).map(&:upcase)
