# an UnboundMethod written to a local inside an expression whose value is
# used is still unbound: calling it raises NoMethodError, binding it runs

class Animal
  def breathe = "air"
end

x = (m = Animal.instance_method(:breathe))
p((m.call rescue $!.class))
p x.class
$g = (u = Animal.instance_method(:breathe))
p((u.call rescue $!.class))
p((u.() rescue $!.class))
p u.bind(Animal.new).call
y = (b = Animal.new.method(:breathe))
p b.call
z = ((w = b.unbind))
p((w.call rescue $!.class))
p w.bind_call(Animal.new)
@iv = (k = Animal.instance_method(:breathe))
p((k.call rescue $!.class))

def in_method
  r = (n = Animal.instance_method(:breathe))
  [r.class, (n.call rescue $!.class)]
end
p in_method
