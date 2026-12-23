# A singleton method of Object (or BasicObject) is on every class's
# singleton chain, ahead of Class's and Module's instance methods, and runs
# with the class it is called on as self
class Module
  def mm = [:module_mm, self, name]
end
class Class
  def cc = [:class_cc, self]
end
class Object
  def self.mm = [:obj, super]
  def self.cc = [:objc, super]
  def self.who = self
  def self.only = 2
end
class Foo; end
class Sub < Foo; end
module Mo; end
p String.mm, Object.mm, Foo.mm, Sub.mm
p Object.cc, Foo.cc
p Foo.who, Sub.who, String.who, Integer.only, Foo.only
p((Mo.only rescue $!.class))
p Mo.mm
class BasicObject
  def self.mm = [:bo, super]
end
p BasicObject.mm, Object.mm, Foo.mm
