# A call that runs before the first def of a method finds none, though the
# program also makes a Method of it elsewhere.
class Grab
  def direct
    A.new.m(1)
  rescue NoMethodError
    :no
  end

  def boxed(x)
    x.m(1)
  rescue NoMethodError
    :no
  end

  def own
    q = A.new.method(:m)
    p q.arity, q.parameters, q.owner, q.call(1)
  end

  def unbound = p(A.instance_method(:m).arity)
end

class A
end

class B
  def m(a) = 3
end

g = Grab.new
p g.direct, g.boxed(A.new), g.boxed(B.new)

class A
  def m(a) = 1
end
p g.direct, g.boxed(A.new), g.boxed(B.new)
g.own
g.unbound

class A
  def m(a, b = 0) = 2
end
p g.direct, g.boxed(A.new), g.boxed(B.new)
g.own
g.unbound
