# A stored Proc whose call runs a define_singleton_method without a receiver
# redefines Base.sfx after the first macro read it, so the macro after it
# waits, refused.
module Macros
  def attribute(name) = (declare(name); define_method("#{name}_#{sfx}") { name.to_s })
end
class Base
  extend Macros
  def self.sfx = "a"
  def self.switch = (define_singleton_method(:sfx) { "b" }; nil)
  UP = proc { switch }
  def self.declare(name) = UP.call
  attribute :title
  attribute :body
end
p Base.instance_methods(false).sort
