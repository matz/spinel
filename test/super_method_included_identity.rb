module Feature
  def read = :included
end
class Parent
  def read = :old
end
class Child < Parent
  include Feature
  def read = :child
end

child = Child.new
top = child.method(:read)
middle = top.super_method
class Parent
  def read = :new
end
class Sibling < Parent
  include Feature
  def read = :sibling
end
other = Sibling.instance_method(:read).super_method
p middle.unbind == other, middle.unbind.hash == other.hash

# An alias installed by an unrelated includer has its own identity.
class Other
  include Feature
  alias fetch read
end
obj = Other.new
p({obj.method(:read) => 1, obj.method(:fetch) => 2}.size)
p({Other.instance_method(:read) => 1, Other.instance_method(:fetch) => 2}.size)
