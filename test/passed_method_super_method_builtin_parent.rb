# super_method of a Method handed through a call, where the method's parent
# is a builtin's: the builtin's Method, bound to the same receiver.
def id(v) = v

class SafeBuffer < String
  def concat(value) = super(value.upcase)
end

class Base
  def f = 1
end

class Child < Base
  def f = 2
end

buf = SafeBuffer.new("a")
m = id(buf.method(:concat))
sm = m.super_method
p sm.owner
p sm.name
p sm
sm.call("b")
p buf
p id(Child.new.method(:f)).super_method.owner
p id(Base.new.method(:f)).super_method
p id(buf.method(:upcase)).super_method
held = [buf.method(:concat), 1][0]
p held.receiver
p held.receiver.class

class Plain
  def to_s = "plain"
end
k = id(Plain.new.method(:to_s)).super_method
p k.owner
p k.name
