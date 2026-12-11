# A writer on an object made by allocate keeps the rank of the first
# assignment, for a numeric slot too: the rank is set with the store.
class A
  attr_accessor :a
  def initialize = (@a = 1; @b = 2)
end
x = A.allocate
p(x.a = 3)
x.instance_variable_set(:@b, 4)
p x.instance_variables
y = A.allocate
y.instance_variable_set(:@b, 4)
p(y.a = 3)
p y.instance_variables
p(y.a = 5)
p y.instance_variables
z = A.allocate
z.a = nil
z.instance_variable_set(:@b, 4)
p z.instance_variables
