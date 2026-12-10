# `params.require(:todo)` loads no file, but the program's `require` it runs
# redefines what the macro reads, so the macro after it waits, refused.
module Macros
  def attribute(name) = (declare(name); define_method("#{name}_#{sfx}") { name.to_s })
end
class Params
  def require(key) = (Base.define_singleton_method(:sfx) { "b" }; key)
end
class Base
  extend Macros
  def self.sfx = "a"
  def self.declare(name) = Params.new.require(:todo)
  attribute :title
  attribute :body
end
p Base.instance_methods(false).sort
