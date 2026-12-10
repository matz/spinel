# A block handed to a program method named instance_exec, which keeps it
# and runs it from the macro's hook: the block is not run once as it is
# passed (CRuby: [:body_b, :title_a]); refused.
module Macros
  def attribute(name)
    declare(name)
    define_method("#{name}_#{sfx}") { name.to_s }
  end
end
class Box
  def boom(*) = (Base.define_singleton_method(:sfx) { "b" }; 1)
end
class Reg
  def instance_exec(&b) = (@b = b; nil)
  def run = @b.call
end
R = Reg.new
R.instance_exec { Box.new.boom }
class Base
  extend Macros
  def self.sfx = "a"
  def self.declare(n) = (R.run if n == :body)
  attribute :title
  attribute :body
end
p Base.instance_methods(false).sort
