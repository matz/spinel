class Root
  def self.read(x = self.name) = [self.name, x]
end
class Parent < Root
  def self.read = :parent
end
class Child < Parent
  def self.read = :child
  def self.capture
    m = method(:read).super_method.super_method
    p m.call
    p [m].first.call
  end
end
class Grandchild < Child
end
Grandchild.capture
Child.capture
