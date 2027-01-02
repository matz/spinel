# spinel: share
# Capturing `method(:==)` on an exception subclass in a program with `Object#==`
# must bind `Exception#==` (not `Object#==`), preserve `#owner`, and still honor
# `private :==` and a subclass's own `==`.

class Object
  def ==(o) = o.equal?(5)
end

class A < StandardError; end
class SubNoMethod < NoMethodError; end
class PrivExc < StandardError
  private :==
end
class OwnExc < StandardError
  def ==(o) = o.equal?(7)
end

a = A.new("m")
a2 = A.new("m")
m = a.method(:==)
p m.call(a), m.call(a2), m.call(5)
p m[a2], m.(5), m === a2
p [a2, 5].map(&m), [a2, 5, a].count(&m)
p m.unbind.bind(a2).call(5), m.unbind.bind(a2).call(a)
p m.owner.equal?(Exception)

def call_eq(x, y) = x.method(:==).call(y)
p call_eq(a, a), call_eq(a, 5)

b = StandardError.new("q")
p b.method(:==).call(b), b.method(:==).call(5)

sn = SubNoMethod.new("m")
p sn.method(:==).call(sn), sn.method(:==).call(5), sn.method(:==).owner.equal?(Exception)

oe = OwnExc.new("m")
p oe.method(:==).call(oe), oe.method(:==).call(7), oe.method(:==).call(5)

def call_priv(x)
  x == x
rescue NoMethodError => e
  "priv:#{e.class}"
end
p call_priv(PrivExc.new("p"))
