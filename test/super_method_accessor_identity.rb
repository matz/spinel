# The inherited method also causes a synthetic reader to be registered.
class Base
  def read = 1
end
class Parent < Base
  attr_reader :read
end
class Child < Parent
  def read = 3
end

top = Child.new.method(:read)
first = top.super_method
class Parent
  attr_reader :read
end
second = top.super_method
p first == second, first.unbind == second.unbind, first.hash == second.hash
p first.source_location.last, second.source_location.last
