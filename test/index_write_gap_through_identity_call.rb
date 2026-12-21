# A write past the end of an Integer or Float Array through a method that
# answers its parameter leaves a nil gap in the Array passed, as a write
# through the Array's own name does: its elements read nil there.
def id(a) = a
b = [1.5]
id(b)[2] = 2.5
b.each { |x| p x }
def same(a) = a
d = [1]
e = same(d)
e[3] = 4
d.each { |x| p x }
class Keep
  def pass(xs) = xs
end
f = [0.5, 1.5]
Keep.new.pass(f)[3] = 3.5
p f.map { |x| x.nil? ? :gap : x }
g = [7.5]
id(g)[0] = 8.5
g.each { |x| p x }
