# Marshal.load calls its argument's to_str: it may define, so a macro whose
# method calls Marshal.load waits, refused.
module Macros
  def attribute(name) = (declare(name); define_method("#{name}_#{sfx}") { name.to_s })
end
class Src
  def to_str = (Base.flip; Marshal.dump(1))
end
module Store
  def self.get = Marshal.load(Src.new)
end
class Base
  extend Macros
  def self.sfx = "a"
  def self.flip = Base.define_singleton_method(:sfx) { "b" }
  def self.declare(n) = Store.get
  attribute :title
  attribute :body
end
p Base.instance_methods(false).sort
