# A def under a method_defined? guard in a module, included by a class that
# has subclasses, answers on the subclasses' objects as on the includer's,
# though a computed send written before the guard keeps the guard to the
# run time.
class Gadget
  def poke(name, value) = __send__(name, value)
end

module Widget
  if Symbol.method_defined?(:name)
    def label = "new"
  end

  if Symbol.method_defined?(:no_such_method_here)
    def kind = "guarded"
  else
    def kind = "plain"
  end
end

class Sprocket
  include Widget
end

class Cog < Sprocket
end

class Pinion < Cog
  def kind = "pinion's own"
end

class Rack < Sprocket
  include Widget
end

[Sprocket.new, Cog.new, Pinion.new, Rack.new].each do |o|
  puts "#{o.class}: #{o.label} #{o.kind}"
end
