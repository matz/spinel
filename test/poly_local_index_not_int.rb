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
