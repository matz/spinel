# An empty `[]` beside objects in an Array keeps the Array boxed: `[[], P.new][0]` is [], in a constant, a local, an
# instance variable and a literal argument, and after a push or a `[]=`.
class P1
  def name = "p1"
end

VS = [[], P1.new]
p VS[0], VS.first
puts VS[1].name

WS = [P1.new, []]
p WS[1]

a = [[], P1.new]
p a[0]
@b = [P1.new, []]
p @b.last
def lit(v) = v[0]
p lit([[], P1.new])

c = [P1.new]
c << []
p c[1]
d = [P1.new]
d[1] = []
p d[1], d[0].name
x, _y = [[], P1.new]
p x
