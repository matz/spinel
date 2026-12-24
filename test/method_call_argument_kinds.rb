# `method(:t).call` takes an argument of a builtin kind, in the class and in an
# override, and an override compiles whatever the call passes.
def w = (p yield) rescue puts("#{$!.class}: #{$!.message[0, 60]}")
class B
  def t(x) = x.class
  def a = method(:t).call(Time.at(0))
  def r = method(:t).call(/a/)
  def e = method(:t).call([1].each)
  def m = method(:t).call(method(:p))
  def i = method(:t).call($stdout)
  def rg = method(:t).call(1..2)
  def ra = method(:t).call(1r)
  def cx = method(:t).call(1i)
  def k = method(:t).call(String)
  def fr = method(:t).call(1.0..2.0)
  def sr = method(:t).call("a".."b")
  def md = method(:t).call("a".match(/a/))
  def pr = method(:t).call(proc {})
end
class C < B
  def t(x) = [1, x.class]
end
[B, C].each { |k| o = k.new; %i[a r e m i rg ra cx k fr sr md pr].each { |n| w { o.public_send(n) } } }

class G
  def t(x) = 1
  def run = method(:t).call(true)
end
class H < G
  def t(x) = x + x
end
p G.new.run
begin
  H.new.run
rescue NoMethodError => e
  puts e.message
end
p H.new.t(2)
