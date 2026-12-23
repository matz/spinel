# spinel: gc-stress
# An unrelated definition of method must not change the descriptor that
# unbind takes from the Method selected at run time.
k = Class.new { def am(a) = a }
puts k.new.method(:am).unbind.inspect.sub(/0x\h+/, "X").sub(/ \S+:\d+>/, ">")

class Other
  def method(x) = x
end

# The same unbind site can see methods with different owners and parameters.
class One
  def f(x) = x
end
class Two
  def f(y) = y
end
def show(m)
  puts m.unbind.inspect.sub(/ \S+:\d+>/, ">")
end
show(One.new.method(:f))
show(Two.new.method(:f))
