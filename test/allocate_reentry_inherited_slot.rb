class Base
  attr_reader :count
  def initialize = @count = 7
  def self.allocate = super
end
class Child < Base
  def self.allocate = super
end
class Grandchild < Child
end
p Base.new.count
p Child.allocate.count
p Grandchild.allocate.count
