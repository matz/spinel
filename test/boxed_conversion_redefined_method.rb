# A boxed `&` or `**` operand converts through the method live where the
# conversion runs: a redefinition after the first use, and an ancestor's
# method a remove_method in a subclass reveals.
class D
  def to_proc = proc { |x| x * 2 }
end
d = [D.new, 1][0]
p [1, 2].map(&d)
class D
  def to_proc = proc { |x| x * 3 }
end
p [1, 2].map(&d)

class Base
  def to_proc = proc { |x| x + 100 }
end
class Sub < Base
  def to_proc = proc { |x| x + 1 }
end
s = [Sub.new, 1][0]
p [1].map(&s)
class Sub
  remove_method :to_proc
end
p [1].map(&s)

def kw(**o) = o
class H
  def to_hash = { a: 1 }
end
h = [H.new, 1][0]
p kw(**h)
class H
  def to_hash = { b: 2 }
end
p kw(**h)
