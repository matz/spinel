# A def further down the load that defines still may define: its body is
# read as an earlier def's is. The macro after `declare`, whose `new` may
# run Box#initialize, waits for it, refused.
module Macros
  def attribute(name)
    declare(name)
    define_method("#{name}_#{sfx}") { name.to_s }
  end
end
class Base
  extend Macros
  def self.sfx = "a"
  def self.declare(n) = Object.new
  attribute :title
  attribute :body
end
class Box
  def initialize = Base.define_singleton_method(:sfx) { "b" }
end
Box.new
p Base.instance_methods(false).sort
