# Kernel#respond_to_missing? as a Method value: bind, bind_call and method.
class Proxy < BasicObject; end
m = Kernel.instance_method(:respond_to_missing?)
p m.bind_call(Proxy.new, :x, false), m.bind(Proxy.new).call(:x, true)
p m.bind_call(Object.new, :x, false), m.bind(1).call(:x, false)
p Object.new.method(:respond_to_missing?).call(:x, false)
p String.method(:respond_to_missing?).call(:x, false)

class Own
  def respond_to_missing?(name, all) = name == :y || super
end
p m.bind_call(Own.new, :y, false), Own.new.respond_to?(:y), Own.new.respond_to?(:z)

begin
  m.bind_call(Proxy.new, :x)
rescue ArgumentError => e
  puts e.message
end

class Aliased
  alias missing? respond_to_missing?
end
p m.arity, m.bind(Proxy.new).arity, Object.new.method(:respond_to_missing?).arity
p Aliased.instance_method(:missing?).arity, Aliased.new.method(:missing?).arity
