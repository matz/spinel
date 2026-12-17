# spinel: gc-stress
# Proc has yield. A Method does not, even when the target is callable.
def identity(x) = x
m = method(:identity)
p m.call("hello")
begin
  m.yield("hello")
rescue NoMethodError => e
  p [e.class, e.name, e.receiver.class, e.args]
end

class MissingSample
  def f(x) = x
end
begin
  MissingSample.instance_method(:f).unknown(1, 2)
rescue NoMethodError => e
  p [e.name, e.receiver.class, e.args]
end

def receiver
  p :receiver
  MissingSample.new.method(:f)
end
begin
  receiver.unknown((p :first; 1), *(p :rest; [2, 3]), k: (p :kw; 4))
rescue NoMethodError => e
  p [e.name, e.receiver.class, e.args]
end
begin
  m.unknown((p :arg; 5), &(p :block; nil))
rescue NoMethodError => e
  p e.args
end
p proc { |x| x }.yield("still callable")

def missing_with_block(m, b)
  m.unknown((p :argument; 1), &b)
rescue => e
  p e.class
end
missing_with_block(m, nil)
missing_with_block(m, 5)
