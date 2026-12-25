# spinel: reject-define-method-name
# The macro's hook calls a method the class inherits from the class above its
# superclass, which writes the instance variable the macro then reads: Ruby
# defines body_b, so the macro is not expanded with the value before it.
module Registry
  def self.add(k) = k.flip
end

module Macros
  def attribute(name)
    declare(name)
    define_method("#{name}_#{sfx}") { name.to_s }
  end
end

class Record
  def self.flip = @sfx = "b"
end

class Model < Record
end

class Base < Model
  extend Macros
  @sfx = "a"
  def self.sfx = @sfx
  def self.declare(n)
    Registry.add(self) if n == :body
    nil
  end
  attribute :title
  attribute :body
end

p Base.instance_methods(false).sort
