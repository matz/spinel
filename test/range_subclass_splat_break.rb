class RR < Range
end
rr = RR.new(3, 6)
a = [*rr]
p a
def f(*x) = x
p f(*rr)
b = [0, *rr, 9]
p b
c, *d = *rr
p c, d
class R < Range
end
r = R.new(1, 10)
r.each { |v| p v; break if v > 2 }
x = r.each { |v| break v * 2 if v > 2 }
p x
p r.find { |v| v > 4 }
