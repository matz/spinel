# An overriding method that yields runs through its proc form. The switch
# must unbox its answer for both implicit and explicit self.
class Parent
  attr_reader :n
  def initialize = @n = 8
  def read = n { 21 }
  def again = self.n { 14 }
end

class Child < Parent
  def n = yield
end
class Grandchild < Child
end
class UnusedOverride < Parent
  def n = 99
end
class ClassOnlyOverride < Parent
  def self.tag = 1
  def n = 99
end

class NilParent
  attr_reader :n
  def initialize = @n = 8
  def read = n
  def again = self.n
end
class UnusedNilOverride < NilParent
  def n = nil
end

p ClassOnlyOverride.tag, Parent.new.read, Child.new.read, Grandchild.new.again
p NilParent.new.read, NilParent.new.again
