# Method#super_method of a class's own def over an included module's method
# steps through the module, with or without a superclass of the program.
module Feature
  def read = :included
end
class Child
  include Feature
  def read = :child
end
m = Child.new.method(:read).super_method
p m.call, m.owner

class Parent
  def read = :old
end
class Kid < Parent
  include Feature
  def read = :kid
end
k = Kid.new.method(:read).super_method
p k.call, k.owner
p k.super_method.call, k.super_method.owner
