# Kernel#require_relative is private, so `Store.require_relative(f)` runs
# it only once the program makes it public for Store: then the call loads
# a file, here one that redefines what the macro reads, and the macro
# after it waits for it, refused.
module Macros
  def attribute(name)
    declare(name)
    define_method("#{name}_#{sfx}") { name.to_s }
  end
end
class Store
  public_class_method :require_relative
end
class Base
  extend Macros
  def self.sfx = "a"
  def self.declare(n) = (Store.require_relative("class_macro_after_public_require_relative_lib/flip") if n == :body)
  attribute :title
  attribute :body
end
p Base.instance_methods(false).sort
