# An alias of Module#public makes Kernel#require_relative public, so
# `Store.require_relative(f)` loads the file, here one that redefines
# what the macro reads. The macro after it waits for it, refused.
module Macros
  def attribute(name)
    declare(name)
    define_method("#{name}_#{sfx}") { name.to_s }
  end
end
class Module
  alias_method :pub, :public
end
Kernel.send(:pub, :require_relative)
class Store
end
class Base
  extend Macros
  def self.sfx = "a"
  def self.declare(n) = (Store.require_relative("class_macro_after_public_require_relative_lib/flip") if n == :body)
  attribute :title
  attribute :body
end
p Base.instance_methods(false).sort
