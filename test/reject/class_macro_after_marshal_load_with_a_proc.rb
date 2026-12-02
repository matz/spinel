# Marshal.load with a proc runs the proc on each object it loads: the proc
# may define, so a macro whose method calls it waits, refused.
module Macros
  def attribute(name) = (declare(name); define_method("#{name}_#{sfx}") { name.to_s })
end
PR = proc { |o| Base.define_singleton_method(:sfx) { "b" }; o }
module Store
  def self.get = Marshal.load(Marshal.dump(1), PR)
end
class Base
  extend Macros
  def self.sfx = "a"
  def self.declare(n) = Store.get
  attribute :title
  attribute :body
end
p Base.instance_methods(false).sort
