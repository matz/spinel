# spinel: reject-define-method-name
# The macro's hook calls a method of another module, which runs a block kept
# before; the block writes the instance variable the macro then reads. Ruby
# defines body_b, so the macro is not expanded with the value before it.
module Registry
  def self.on(&blk) = @hook = blk
  def self.add(n) = @hook.call(n)
end

module Macros
  def attribute(name)
    declare(name)
    define_method("#{name}_#{sfx}") { name.to_s }
  end
end

class Base
  extend Macros
  Registry.on { |n| @sfx = "b" }
  @sfx = "a"
  def self.sfx = @sfx
  def self.declare(n)
    Registry.add(n) if n == :body
    nil
  end
  attribute :title
  attribute :body
end

p Base.instance_methods(false).sort
