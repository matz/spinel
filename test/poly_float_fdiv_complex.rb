# Float#fdiv of a Complex is the Complex quotient, on a Float known only at
# run time too (a yield's value, a mixed Array's element); Integer#fdiv of
# one raises RangeError as CRuby's does.
def y(v) = yield(v)
y("emi") { |v| v } if ARGV.size > 99
p y(1.5) { |v| v }.fdiv(Complex(2))
x = [1.5, "a"][0]
p x.fdiv(Complex(2, 1))
p x.fdiv(2)
p 1.5.fdiv(Complex(2))
n = [3, "a"][0]
p((n.fdiv(Complex(2)) rescue $!.class))
p n.fdiv(2)
