class Parent
end
class Child < Parent
  def self.read = 0
end

p Child.method(:read).super_method.nil?
class Parent
  def self.read = [self, 1]
end
first = Child.method(:read).super_method
class Parent
  def self.read = [self, 2]
end
p first.call, Child.method(:read).super_method.call
