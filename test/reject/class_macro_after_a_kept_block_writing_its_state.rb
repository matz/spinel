# spinel: reject-define-method-name
# A block kept before the class body writes @sfx runs after it, and writes
# it too: Ruby defines title_b.
module Registry
  def self.on(&blk) = @hook = blk
  def self.fire = @hook.call
end

module Macros
  def attribute(name)
    define_method("#{name}_#{sfx}") { name.to_s }
  end
end

class Base
  extend Macros
  Registry.on { @sfx = "b" }
  @sfx = "a"
  def self.sfx = @sfx
  Registry.fire
  attribute :title
end

p Base.instance_methods(false).sort
