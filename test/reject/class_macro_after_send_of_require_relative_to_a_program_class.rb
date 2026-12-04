# A send runs a private method too: `Store.send(:require_relative, f)`
# reaches Kernel#require_relative and loads a file, here one that
# redefines what the macro reads. The macro after it waits for it,
# refused.
module Macros
  def attribute(name)
    declare(name)
    define_method("#{name}_#{sfx}") { name.to_s }
  end
end
class Store
end
class Base
  extend Macros
  def self.sfx = "a"
  def self.declare(n) = (Store.send(:require_relative, "class_macro_after_public_require_relative_lib/flip") if n == :body)
  attribute :title
  attribute :body
end
p Base.instance_methods(false).sort
