# The class and the name are parameters. The Method keeps its receiver
# after the helper returns.
class Red
  def self.color(v) = [:red, v]
end
class Blue
  def self.color(v) = [:blue, v]
end
class Plain; end

def capture(k, name) = k.method(name)

[Red, Blue].each do |k|
  m = capture(k, :color)
  p m.call(2), m.name, m.arity
end
begin
  capture(Plain, :color)
rescue NameError => e
  p e.name
end

def literal(k) = k.method(:color)

def report
  p yield
rescue NameError => e
  p [e.class, e.name]
end

report { capture(Red, "color").call(3) }
report { capture(Plain, :color) }
report { literal(Blue).call(4) }
report { literal(Plain) }
