# A boxed local read only as an Array index (and in arithmetic) keeps the
# value it holds: an index converts through #to_int, truncates a Float and
# raises for a String, and the arithmetic sees the value itself.

class Two
  def to_int = 2
end

a = [10, 20, 30, 40]

o = [Two.new, 1][0]
p a[o]
p a.at(o)
p a[o, 2]

w = [Two.new, "s"][0]
b = a.dup
b[w] = 99
p b

s = ["s", 1][0]
p((a[s] rescue $!))

f = [2.7, 1][0]
p a[f] + f

r = [Rational(5, 2), "s"][0]
p a[r] * r

i = [3, "s"][0]
p a[i] - i

# the non-Integer value reaches the local through a splat, a local the
# Array literal itself reads, or Array#fetch's default and block
g = [*[2.7, "s"]][0]
p a[g] + g

x = 1.5
x = [x]
h = x[0]
p a[h] + h

d = [1].fetch(5, 2.7)
p a[d] + d

e = [1].fetch(5) { 3.5 }
p a[e] + e

n = [*[1, 2]][0]
p a[n] + n

# a splat of a value that is not an Array holds that value, and a
# block's `next` answers its value as the tail does
k = [*2.7][0]
p a[k] + k

m = [*nil, *2][0]
p a[m] + m

q = [1].fetch(5) { |j| next 3.5 if j == 5; 1 }
p a[q] + q

u = [1].fetch(5) { [1].each { next 9.5 }; 2 }
p a[u] + u
