# spinel: reject-define-method-name
# The macro's hook calls a method of another module, which writes the
# instance variable the macro then reads through a reader: Ruby defines
# body_b, so the macro is not expanded with the value the class body wrote.
module Registry
  def self.add(k) = k.flip
end

module Macros
  def attribute(name)
    declare(name)
    define_method("#{name}_#{sfx}") { name.to_s }
  end
end

class Base
  extend Macros
  @sfx = "a"
  def self.sfx = @sfx
  def self.flip = @sfx = "b"
  def self.declare(n)
    Registry.add(self) if n == :body
    nil
  end
  attribute :title
  attribute :body
end

p Base.instance_methods(false).sort
