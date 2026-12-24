class Lib
  def inner(into: {}) = (into[:v] = 1)
  def outer(**kw) = inner(**kw)
  def outer2(**kw) = self.inner(**kw)
  def outer3(**kw)
    h = kw
    inner(**h)
  end
  def outer4(**kw) = other(**kw)
  def other(**kw2) = inner(**kw2)
  def outer5(**kw) = send(:inner, **kw)
  def outer6(**kw) = inner(into: kw[:into])
  def outer7(a = 1, **kw) = inner(a: 2, **kw) rescue inner(**kw)
end
class Sub < Lib
  def outer8(**kw) = Lib.new.inner(**kw)
  def inner(into: {}) = (into[:s] = 2)
end
l = Lib.new
%i[outer outer2 outer3 outer4 outer5 outer6].each do |m|
  b = {}
  l.public_send(m, into: b)
  p [m, b]
end
b = {}
Sub.new.outer8(into: b)
p [:outer8, b]
b = {}
Sub.new.outer(into: b)
p [:sub_outer, b]
def free(**kw) = Lib.new.inner(**kw)
b = {}
free(into: b)
p [:free, b]
