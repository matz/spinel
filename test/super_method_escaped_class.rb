# Neither override reads self, but the Method must keep its class through
# storage, an inherited lookup and each step of super_method.
class Root
  def self.read = self
end

class Parent < Root
  def self.read = :parent
end

class Child < Parent
  def self.read = :child
  def self.capture = method(:read)
end

class Grandchild < Child
end

p [Parent.method(:read)].first.super_method.call
p [Grandchild.method(:read)].first.super_method.super_method.call
p [Grandchild.capture].first.super_method.super_method.call
