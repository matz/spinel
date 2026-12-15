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

p Parent.new.read, Child.new.read, Grandchild.new.again
