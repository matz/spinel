class Root
  def read = 10
end
class Base < Root
  def read = 8
end
class Parent < Base
  def read = 1
end
class Child < Parent
  def read = 0
end

top = Child.new.method(:read)
class Parent
  def read = 3
end
saved = top.super_method
p saved.super_method.call
class Base
  undef_method :read
end
# An undef above the saved owner blocks Root even in a multi-step lookup.
p saved.super_method, top.super_method.super_method
class Base
  def read = 2
end
p saved.super_method.call, top.super_method.super_method.call
