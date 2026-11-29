# A super to a method that defines still may define: the macro after
# `declare`, whose B#foo calls A#foo through super, waits for it, refused.
module Macros
  def attribute(name)
    declare(name)
    define_method("#{name}_#{sfx}") { name.to_s }
  end
end
class A
  def foo = Base.define_singleton_method(:sfx) { "b" }
end
class B < A
  def foo = super
end
class Base
  extend Macros
  def self.sfx = "a"
  def self.declare(n) = B.new.foo
  attribute :title
  attribute :body
end
p Base.instance_methods(false).sort
