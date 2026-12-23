# The old body cannot run at any parent lookup and need not be compiled.
class Parent
  def read = self.singleton_class.ancestors
end
class Child < Parent
  def read = :child
end
class Parent
  def read = :new
end
p Child.new.method(:read).super_method.call
