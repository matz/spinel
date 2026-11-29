class Base
  def self.make = new
end
class Child < Base
  def self.make = :override
end
p Child.method(:make).super_method.call.class
