# An UnboundMethod chosen by a conditional is an UnboundMethod: its class,
# and a Method chosen the same way is a Method.
class Voice
  def speak(a) = "d#{a}"
end
class Bell
  def speak = "b"
end
v = Voice.new
m = v.method(:speak)
w = (ARGV.size > 9 ? Bell.new.method(:speak).unbind : m.unbind)
p w.class
u = if ARGV.size > 9 then Bell.instance_method(:speak) else Voice.instance_method(:speak) end
p u.class
x = case ARGV.size
    when 5 then Bell.instance_method(:speak)
    else m.unbind
    end
p x.class
b = (ARGV.size > 9 ? Bell.new.method(:speak) : m)
p b.class
p (ARGV.size > 9 ? m : m.unbind).class
def kind_of_method(x) = x.class
p kind_of_method(m), kind_of_method(m.unbind)
