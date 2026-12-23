# spinel: reject-define-method-name
# A lambda kept before the class body writes @sfx calls a method that writes
# it, and runs after: Ruby defines title_b.
module Macros
  def attribute(name)
    define_method("#{name}_#{sfx}") { name.to_s }
  end
end

class Base
  extend Macros
  def self.sfx = @sfx
  def self.poke = @sfx = "b"
  hook = -> { poke }
  p @sfx
  @sfx = "a"
  hook.call
  attribute :title
end

p Base.instance_methods(false).sort
