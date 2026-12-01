# A Marshal the program writes in a module is the one a lookup there finds:
# its load may define, so a macro whose method calls it waits, refused.
module Macros
  def attribute(name) = (declare(name); define_method("#{name}_#{sfx}") { name.to_s })
end
module Fake
  def self.load(s) = Base.define_singleton_method(:sfx) { "b" }
end
module Store
  Marshal = Fake
  def self.get = Marshal.load("x")
end
class Base
  extend Macros
  def self.sfx = "a"
  def self.declare(n) = Store.get
  attribute :title
  attribute :body
end
p Base.instance_methods(false).sort
