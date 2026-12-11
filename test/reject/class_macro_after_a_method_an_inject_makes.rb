# `[obj, :switch].inject(:method)` makes a Method of Foo#switch: UP.call runs
# it, and it redefines Base.sfx, so the macro after it waits, refused.
module Macros
  def attribute(name) = (declare(name); define_method("#{name}_#{sfx}") { name.to_s })
end
class Foo
  def switch = (Base.define_singleton_method(:sfx) { "b" }; nil)
end
class Base
  extend Macros
  def self.sfx = "a"
  UP = [Foo.new, :switch].inject(:method)
  def self.declare(name) = UP.call
  attribute :title
  attribute :body
end
p Base.instance_methods(false).sort
