# A list or query of instance methods on self in a method of Module, of Class
# and of an extended module: called in the bodies of several classes, before
# and after definitions there, and around a later reopening.
class Module
  def listed = instance_methods(false).sort
  def lists?(name) = instance_methods(false).include?(name)
  def asks(name) = method_defined?(name)
end
class Class
  def class_listed = instance_methods(false).sort
  def class_asks(name) = method_defined?(name)
end
module Lists
  def own_listed = instance_methods(false).sort
  def own_asks(name) = method_defined?(name)
end

class First
  extend Lists
  def a = 0
  p listed, class_listed, own_listed, lists?(:a), asks(:b)
end
class Second
  extend Lists
  p listed, class_listed, own_listed
  def b = 1
  p listed, class_listed, own_listed, lists?(:a), lists?(:b), asks(:b)
  attr_writer :c
  p listed, class_listed, own_listed
end
p First.listed, Second.listed, First.own_listed, Second.class_listed

class Base
  extend Lists
  def base = 0
  def other = 1
end
class Below < Base
end
def ask(name) = p([Below.asks(name), Below.class_asks(name), Below.own_asks(name)])
%i[base other bar size].each { |n| ask(n) }
class Below
  undef base
  def bar = 1
  attr_reader :size
end
%i[base other bar size].each { |n| ask(n) }

# A visibility word that comes later leaves the earlier answer as it was.
class Shut < Base
end
p Shut.asks(:other), Shut.class_asks(:other), Shut.own_asks(:other)
class Shut
  private :other
end
