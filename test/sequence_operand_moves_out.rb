# `(f; x)` where its owner evaluates it first: a receiver, a written value, a
# first argument. The statements run ahead of the owner, so the operand is
# read as the plain form is.
g = ("e".dup; [Enumerator, 1][0]).new { |y| y << 1 << 2 }
p (Object.new; ("e".dup; g).lazy).map { |x| x * 2 }.first(2)

class T
  def a = 1
end
p ("e".dup; :instance_methods.to_proc).call(T, false)

n = 0
l = (Object.new; (1..5)).lazy.map { |x| n += 1; x * 2 }
p ("e".dup; ("e".dup; l).select { |x| x > 4 }).first(2)
p n

# the order stays
def say(x) = (puts x; x)
p((say(1); [say(2)]).push(say(3)))
s = nil
p s&.foo((say(:never); 1))
x = 1
p [x, (x = 2; x)]
a = [0]
p defined?((0; a)[0])
def ret(f)
  return (say(4); 1), 2 if f
  (say(5); 3)
end
p ret(true), ret(false)
i = 0
print i while (i += 1; i) < 4
puts
p [*(say(6); [1, 2]), (say(7); 3)]
p a.push((a = [9]; 4)), a

# `(f; self).m` calls no private method
class T
  def b = (say(8); self).c
  private def c = 1
end
begin
  T.new.b
rescue NoMethodError
  puts "private"
end
