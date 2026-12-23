# super from a class method, a module's singleton method or a module_function copy, past the class sides of the
# chain: Object's and BasicObject's class methods, then the instance methods of a reopened Class, Module, Object
# or Kernel, which every class or module object has.
class Object
  def who(x, y = 2) = "Object#who #{self} #{x} #{y}"
  def foo = "Object#foo"
  def self.foo = "Object.foo"
end
module Kernel
  def kwho = "Kernel#kwho #{self}"
end
class Module
  def mwho = "Module#mwho #{self}"
end
class Class
  def cwho = "Class#cwho #{self}"
end
class A
  def self.who(x) = super
  def self.kwho = super
  def self.mwho = super
  def self.cwho = super
end
class B < A
end
class D
  def self.foo = super
end
class C
  def self.who(x) = super(x, 9)
end
module M
  def self.who(x) = super
  def self.kwho = super
  def self.mwho = super
  def self.cwho = (super rescue $!.class)
end
module F
  def foo = (super rescue :nm)
  module_function :foo
end
p [M.who(4), M.kwho, M.mwho, M.cwho]
p [A.who(1), B.who(3), C.who(1), A.kwho, A.mwho, A.cwho]
p F.foo
p D.foo
class BasicObject
  def self.bar = "BasicObject.bar"
end
class X < BasicObject
  def self.foo = super
  def self.bar = super
end
p X.foo, X.bar
class Object
  def ow = "Object#ow #{self}"
  def self.ow = super
end
p Object.ow
