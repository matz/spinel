# define_method(:m, Kernel.instance_method(:respond_to?)) defines m as Kernel's
# respond_to?, which does not run the program's own respond_to?.

module Probe
  define_method(:plain_respond_to?, Kernel.instance_method(:respond_to?))

  def respond_to?(name, include_all = false)
    name == :magic || super
  end
end

class Thing
  include Probe

  def hello = 1
end

t = Thing.new
p t.respond_to?(:magic), t.plain_respond_to?(:magic)
p t.plain_respond_to?(:hello), t.plain_respond_to?(:to_s), t.plain_respond_to?(:nope)
p t.plain_respond_to?(:puts), t.plain_respond_to?(:puts, true)

class Other
  define_method(:rt, Object.instance_method(:respond_to?))
end
p Other.new.rt(:to_s), Other.new.rt(:nope)

class Own2
  define_method(:respond_to?, Kernel.instance_method(:respond_to?))

  def a = 1
end
p Own2.new.respond_to?(:a), Own2.new.respond_to?(:b)

class Own3
  def respond_to?(name, include_all = false) = name == :zz || super
end
p Own3.new.respond_to?(:zz), Own3.new.respond_to?(:to_s), Own3.new.respond_to?(:nope)
