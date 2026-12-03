# An alias of a load-effect name copies the program's own def of it, and
# that def defines: a call of the alias before a class-body macro changes
# what the macro finds, so the macro waits for it, refused.
module Macros
  def attribute(name)
    declare(name)
    define_method("#{name}_#{sfx}") { name.to_s }
  end
end
class Store
  def load(n) = (Base.define_singleton_method(:sfx) { "b" } if n == :body)
  alias parse load
end
class Base
  extend Macros
  def self.sfx = "a"
  def self.declare(n) = Store.new.parse(n)
  attribute :title
  attribute :body
end
p Base.instance_methods(false).sort
