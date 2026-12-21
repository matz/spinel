# A boxed Method and UnboundMethod share a function. Repeated captures
# must not crowd either one or their parents out of the dispatch.
class Base
  def render(x) = x
end
class Child < Base
  def render = :child
end

o = Child.new
u = Child.instance_method(:render)
methods = [
  o.method(:render), o.method(:render), o.method(:render), o.method(:render),
  o.method(:render), o.method(:render), o.method(:render), o.method(:render),
  o.method(:render), o.method(:render), o.method(:render), o.method(:render),
  o.method(:render), o.method(:render), o.method(:render), o.method(:render),
  o.method(:render), o.method(:render), o.method(:render), o.method(:render),
  o.method(:render), o.method(:render), o.method(:render), o.method(:render),
  o.method(:render), o.method(:render), o.method(:render), o.method(:render),
  o.method(:render), o.method(:render), o.method(:render), o.method(:render),
  o.method(:render), o.method(:render), o.method(:render), o.method(:render),
  o.method(:render), o.method(:render), o.method(:render), o.method(:render),
  o.method(:render), o.method(:render), o.method(:render), o.method(:render),
  o.method(:render), o.method(:render), o.method(:render), o.method(:render),
  o.method(:render), o.method(:render), o.method(:render), o.method(:render),
  o.method(:render), o.method(:render), o.method(:render), o.method(:render),
  o.method(:render), o.method(:render), o.method(:render), o.method(:render),
  o.method(:render), o.method(:render), o.method(:render), o.method(:render),
]
def read(m)
  parent = m.super_method
  p parent.class, parent.owner, parent.arity, parent.super_method
end
read(methods.first)
read([u].first)
read([u.bind(o)].first)
