# A def a decided `method_defined?` guard drops makes no method, but a builtin
# of its name may still run a block the program stored: `CACHE[n]` runs the
# Hash's default block, which redefines Base.sfx, so the macro after it waits,
# refused.
module Macros
  def attribute(name) = (declare(name); define_method("#{name}_#{sfx}") { name.to_s })
end
CACHE = Hash.new { |h, k| h[k] = (def Base.sfx = "b") }
class Config
  def [](key) = 1
  def [](key) = 2 unless method_defined?(:[])
end
class Base
  extend Macros
  def self.sfx = "a"
  def self.declare(name) = CACHE[name]
  attribute :title
  attribute :body
end
p Base.instance_methods(false).sort
