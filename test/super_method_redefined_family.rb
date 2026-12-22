# The receiver can acquire an override after its subclass is already
# defined. Parent lookup starts at the function captured on each run.
class Base
  def read = 1
end
class Child < Base
  def read = 2
  def check
    m = method(:read)
    p m.owner, m.unbind.bind(self).super_method.call
  end
end
class Leaf < Child
end
class Tip < Leaf
  def read = 4
end

Tip.new.check
Leaf.new.check
class Leaf
  def read = 3
end
class Base
  def read = 5
end
Tip.new.check
Leaf.new.check
Child.new.check
