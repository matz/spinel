# A block given to a Method's reader (super_method, owner, arity) is no part
# of the call, on a Method read back out of an Array too; and a bare
# method(:m) in an instance method of a String subclass keeps self as the
# String it is, which its super_method binds.
def y(v) = yield(v)
class Root
  def self.read = self
end
class Parent < Root
  def self.read = :parent
end
p [Parent.method(:read)].first.super_method { }.call
m = Parent.method(:read)
p m.super_method { }.call, m.owner { }, m.arity { }

class SafeBuffer < String
  def concat(value)
  end
  def safe_concat(value)
    y(method(:concat)) { |mm| mm }.super_method.call(value)
  end
  def me = method(:concat).receiver
end
b = SafeBuffer.new("<p>")
b.safe_concat("x")
puts b
p b.me, b.me.class
