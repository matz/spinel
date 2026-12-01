# CRuby's Marshal.load calls back the loaded object's marshal_load: it may
# define, so a macro whose method calls Marshal.load waits, refused.
module Macros
  def attribute(name) = (declare(name); define_method("#{name}_#{sfx}") { name.to_s })
end
class Pt
  def initialize(x) = @x = x
  def marshal_dump = [@x]
  def marshal_load(a) = (Base.flip; @x = a[0])
end
module Store
  def self.get = Marshal.load(Marshal.dump(Pt.new(1)))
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
