# A multiple assignment whose value is read, with a right-hand Integer or
# Float that can be nil: the targets and the value take the nil.
class K
  def initialize(v) = (@a = 1; @b = 2.5; @v = v)
  def swap
    x = (@a, @b = [@v, :s][0], @v)
    p [@a, @b], x
  end
end
K.new(3).swap
K.new(nil).swap

def f(v)
  a = 1; b = 2.5
  x = (a, b = v, v)
  p [a, b], x
end
f(3)
f(nil)

def g(w)
  a = 1.5; b = 2
  x = (a, b = w, 7)
  p [a, b], x
end
g(1.25)
g(nil)

def h(v)
  r = []
  r << (a, b = v, v + 0.0 if v)
  p r, a, b
end
h(2)
h(nil)
