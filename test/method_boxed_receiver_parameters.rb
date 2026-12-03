# Method#parameters of a Method taken from a boxed receiver lists the
# parameters of the method the receiver's class answers, not those of the
# wrapper that calls it.
class Voice
  def speak(a, b = 2) = "d#{a}"
end
class Bell
  def speak(*xs, k: 1, &blk) = "b"
end
[Voice.new, Bell.new].each do |d|
  m = d.method(:speak)
  p m.parameters
end
d = Voice.new
d = 2.5 if ARGV.size > 99
m = d.method(:speak)
p m.parameters, m.arity, m.call(1)
x = ["ab", 3][ARGV.size]
p x.method(:upcase).parameters
