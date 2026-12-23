# A class under BasicObject that takes methods of Kernel by define_method.
bare = Class.new(BasicObject) do
  [:respond_to?, :respond_to_missing?, :is_a?, :class].each do |m|
    define_method(m, ::Kernel.instance_method(m))
  end

  def shown = "shown"
end
o = bare.new
p o.respond_to?(:nothing), o.respond_to?(:shown), o.respond_to?(:is_a?)
p o.is_a?(::BasicObject), o.is_a?(::Kernel), o.class == bare
p o.__send__(:respond_to_missing?, :nothing, true)
begin
  o.__send__(:respond_to_missing?, :nothing)
rescue ArgumentError => e
  puts e.message
end

# an alias of the method in a class under Object
class Aliased
  alias missing? respond_to_missing?
  public :missing?
end
p Aliased.new.missing?(:x, false)
