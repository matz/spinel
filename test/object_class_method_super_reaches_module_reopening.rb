# super from Object's own class method reaches an instance method of a reopened Module or Class, which runs on
# Object.
class Module
  def mm(x = 1) = [:module_mm, self, x]
  def mx(x = 1) = [:module_mx, self, x]
  def mname = "Module#mname #{name}"
end
class Class
  def cc = [:class_cc, self]
end
class Object
  def self.mm = [:obj, super]
  def self.mx = [:obj, super(7)]
  def self.mname = super
  def self.cc = [:objc, super]
end
p Object.mm
p Object.mx
p Object.mname
p Object.cc
