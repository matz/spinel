class Base < Struct.new(:x)
  def self.wrap = saved(3)
  def self.method_missing(name, *args) = :base
end

class Child < Base
  def self.method_missing(name, *args) = :child
end

p Child.wrap    # before the alias capture
class << Base
  alias saved []
end
p Child.wrap.class    # after the alias capture
