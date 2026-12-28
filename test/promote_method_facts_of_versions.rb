# What a Method of a receiver of any class says of its def (arity, parameters, place), and the def it keeps, where the
# def is one of several versions of the method, in a program whose own == answers no true or false.
class Expr
  attr_reader :s

  def initialize(s) = @s = s
  def ==(o) = Expr.new("#{s} = #{o}")
end
p((Expr.new("a") == 1).s)

class Grab
  def of(x)
    q = x.method(:m)
    p q.arity, q.parameters, q.source_location[1]
  rescue NameError
    p :none
  end

  def kept(x)
    p x.method(:n).unbind.bind(x).call(1)
  rescue NameError
    p :none
  end

  def run(x)
    p x.m(1), x.n(1)
  rescue NoMethodError
    p :no
  end

  def direct
    p A.new.m(1), A.new.n(1)
  rescue NoMethodError
    p :no
  end
end

class A
end
class B
  def m = 3
  def n(a) = a + 3
end
Grab.new.run(A.new)
Grab.new.direct
Grab.new.of(A.new)
Grab.new.kept(A.new)
class A
  def m(a) = 1
  def n(a) = a + 1
end
Grab.new.run(A.new)
Grab.new.direct
[A.new, B.new].each do |x|
  Grab.new.of(x)
  Grab.new.kept(x)
end
class A
  def m(a, b) = 2
  def n(a) = a + 2
end
[A.new, B.new].each do |x|
  Grab.new.of(x)
  Grab.new.kept(x)
end
