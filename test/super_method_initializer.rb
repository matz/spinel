class Base
  def self.make(value) = new(value)
  def initialize(value) = (@label = "parent")
  def label = @label
end
class Child < Base
  def self.make(value) = :override
  def initialize(value) = (@label = "child")
end
p Child.new("ordinary").label
object = Child.method(:make).super_method.call("captured")
p [object.class, object.label]
