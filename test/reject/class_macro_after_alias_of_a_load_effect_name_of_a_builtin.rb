# An alias of a load-effect name that the class does not define itself
# copies the builtin: here Kernel#extend, which mixes a module in. A call
# of the alias before a class-body macro may change what the macro finds
# (Sfx#sfx now comes ahead of Macros#sfx), so the macro waits for it,
# refused.
module Macros
  def sfx = "a"
  def attribute(name)
    declare(name)
    define_method("#{name}_#{sfx}") { name.to_s }
  end
end
module Sfx
  def sfx = "b"
end
class Object
  alias mix extend
end
class Base
  extend Macros
  def self.declare(n) = (mix(Sfx) if n == :body)
  attribute :title
  attribute :body
end
p Base.instance_methods(false).sort
