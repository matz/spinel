# << and >> of Integer and String redefined, on values whose class only the run tells
class Integer
  def <<(o) = 1000 + o
  def >>(o) = 2000 + o
end
class String
  def >>(o) = [self, o]
end
def v(i) = [1, [1], +"a", proc { |x| x * 2 }, 2**70, 1.5][i]
def l(a, b) = a << b
def r(a, b) = a >> b
p l(v(0), 2), l(v(1), 2), l(v(2), "b"), l(v(4), 1)
p l(v(3), proc { |x| x + 1 }).call(5)
p r(v(0), 1), r(v(2), 1), r(v(4), 1)
p((l(v(5), 1) rescue $!.message))
p((r(v(5), 1) rescue $!.message))
p 1 << 2, 8 >> 1
