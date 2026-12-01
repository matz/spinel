# CRuby's Marshal.load calls back the class's _load: it may define, so a
# macro whose method calls Marshal.load waits, refused.
module Macros
  def attribute(name) = (declare(name); define_method("#{name}_#{sfx}") { name.to_s })
end
class Q
  def initialize(x) = @x = x
  def _dump(l) = @x.to_s
  def self._load(s) = (Base.flip; new(s.to_i))
end
module Store
  def self.get = Marshal.load(Marshal.dump(Q.new(1)))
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
