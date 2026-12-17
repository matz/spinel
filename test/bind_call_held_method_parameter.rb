class A
  def f = :f
  def apply(m) = m.original_name
end
class B
  def g(x) = x
end
a = A.new
u = [a.method(:apply).unbind, B.new.method(:g).unbind]
p a.apply(a.method(:f))
p u.last.bind_call(B.new, "s")
