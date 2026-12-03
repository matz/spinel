# `Store.load(f)` in Base finds Base's own constant Store, which holds
# Kernel, not the top-level class Store: Kernel.load loads the file, here
# one that redefines what the macro reads. A constant of the receiver's
# name written anywhere other than by a class or module header may be
# the one a lookup finds, so the macro after the call waits for it,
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
  Store = Kernel
  extend Macros
  def self.sfx = "a"
  def self.declare(n) = (Store.load(File.join(__dir__, "class_macro_after_public_require_relative_lib/flip.rb")) if n == :body)
  attribute :title
  attribute :body
end
p Base.instance_methods(false).sort
