# A Marshal.load the program defines runs instead of the builtin's: it may
# define, so a macro whose method calls it waits, refused.
module Macros
  def attribute(name) = (declare(name); define_method("#{name}_#{sfx}") { name.to_s })
end
def Marshal.load(s) = Base.define_singleton_method(:sfx) { "b" }
module Store
  def self.get = Marshal.load(Marshal.dump(1))
end
class Base
  extend Macros
  def self.sfx = "a"
  def self.declare(n) = Store.get
  attribute :title
  attribute :body
end
p Base.instance_methods(false).sort
