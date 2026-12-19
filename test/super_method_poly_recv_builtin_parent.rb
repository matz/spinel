# super_method of a Method captured on a value that may hold more than one
# class answers the builtin's method behind the class's own.
class SafeBuffer < String
  def concat(value) = super(value.upcase)
end

class Quiet < SafeBuffer
end

class Loud < SafeBuffer
  def concat(value) = super(value + "!")
end

class A
  def f = 1
end

class B < A
  def f = 2
end

y = SafeBuffer.new("a")
y = 1 if ARGV.size > 99
sm = y.method(:concat).super_method
p sm
p sm.call("b")
p y

q = Quiet.new("q")
q = [1] if ARGV.size > 99
p q.method(:concat).super_method

l = Loud.new("l")
l = :sym if ARGV.size > 99
p l.method(:concat).super_method.call("m")

x = B.new
x = 1 if ARGV.size > 99
p x.method(:f).super_method.call
