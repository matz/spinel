# An object with a singleton class is named by its address in a
# NoMethodError's message, `#<K:0x...>`, not as "an instance of K", and a
# super in its own method_missing that no method above answers raises the
# NoMethodError of the name it was called for
class K
  def inspect = "KK"
  def to_s = "ks"
end
def desc(e, name, cls)
  e.message.match?(/\Aundefined method '#{name}' for #<#{cls}:0x\h+>\z/)
end
o = Object.new
def o.foo = 1
begin; o.bar; rescue NoMethodError => e; p e.name, desc(e, "bar", "Object"); end
k = K.new
def k.foo = 1
p k.foo
begin; k.bar(1, 2); rescue NoMethodError => e; p e.name, e.args, e.receiver.equal?(k), desc(e, "bar", "K"); end
m = K.new
def m.method_missing(n, *a) = n == :hi ? :hello : super
p m.hi
begin; m.qq(1); rescue NoMethodError => e; p e.name, e.args, e.receiver.equal?(m), desc(e, "qq", "K"); end
n = Object.new
def n.method_missing(n, *a)
  super
end
begin; n.ww; rescue NoMethodError => e; p e.name, e.args, desc(e, "ww", "Object"); end
# a plain instance is still "an instance of"
begin; K.new.bar; rescue NoMethodError => e; p e.message; end
class H
  private def hid = 1
end
h = H.new
def h.foo = 1
begin; h.hid; rescue NoMethodError => e; p e.message.match?(/\Aprivate method 'hid' called for #<H:0x\h+>\z/); end
q = K.new
def q.method_missing(n, *r) = super(n, *r)
begin; q.zz(3); rescue NoMethodError => e; p e.name, e.args, desc(e, "zz", "K"); end
