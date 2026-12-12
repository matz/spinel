# A class held in a block-written slot can capture its own method, one
# inherited from the parent, or a method supplied by a module.
module Carrier
  def via_module = :included
end
class Origin
  def inherited_value = :parent
end
class Destination < Origin
  include Carrier
  def own_value = :child
end

klass = nil
p((klass.instance_method(:own_value) rescue $!.class))
[Destination].each { |k| klass = k }
p klass.instance_method(:own_value).owner
p klass.instance_method("inherited_value").owner
p klass.instance_method(:via_module).owner
p((klass.instance_method(:missing) rescue $!.class))
