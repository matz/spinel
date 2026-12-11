# `pair(&:method)` calls `method` on the first value yielded with the second
# as its argument, so it makes a Method though the source gives it no name:
# UP.call runs Foo#switch, which redefines Base.sfx, so the macro after it
# waits, refused.
module Macros
  def attribute(name) = (declare(name); define_method("#{name}_#{sfx}") { name.to_s })
end
class Foo
  def switch = (Base.define_singleton_method(:sfx) { "b" }; nil)
end
def pair = yield(Foo.new, :switch)
class Base
  extend Macros
  def self.sfx = "a"
  UP = pair(&:method)
  def self.declare(name) = UP.call
  attribute :title
  attribute :body
end
p Base.instance_methods(false).sort
