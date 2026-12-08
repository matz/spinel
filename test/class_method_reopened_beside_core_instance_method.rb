# A class method the program defines and reopens later answers by the body live
# at each call, where an instance method of the same name sits behind it in
# Module, Class, Object, Kernel or BasicObject, or as a top-level def, and the
# caller is a top-level def, a class method or a Module method.

class Module
  def module_top = :shadow
end
class Module
  def module_cls = :shadow
end
class Module
  def module_mod = :shadow
end
class Object
  def object_top = :shadow
end
class Object
  def object_cls = :shadow
end
class Object
  def object_mod = :shadow
end
module Kernel
  def kernel_top = :shadow
end
module Kernel
  def kernel_cls = :shadow
end
module Kernel
  def kernel_mod = :shadow
end
def top_top = :shadow
def top_cls = :shadow
def top_mod = :shadow
class Class
  def class_top = :shadow
end
class Class
  def class_cls = :shadow
end
class Class
  def class_mod = :shadow
end
class BasicObject
  def basicobject_cls = :shadow
end
class L_module_top; def self.module_top = :own; end
def call_module_top = L_module_top.module_top
class L_module_cls; def self.module_cls = :own; end
class C_module_cls; def self.call = L_module_cls.module_cls; end
class L_module_mod; def self.module_mod = :own; end
class Module; def call_module_mod = L_module_mod.module_mod; end
class C_module_mod; def self.call = call_module_mod; end
class L_object_top; def self.object_top = :own; end
def call_object_top = L_object_top.object_top
class L_object_cls; def self.object_cls = :own; end
class C_object_cls; def self.call = L_object_cls.object_cls; end
class L_object_mod; def self.object_mod = :own; end
class Module; def call_object_mod = L_object_mod.object_mod; end
class C_object_mod; def self.call = call_object_mod; end
class L_kernel_top; def self.kernel_top = :own; end
def call_kernel_top = L_kernel_top.kernel_top
class L_kernel_cls; def self.kernel_cls = :own; end
class C_kernel_cls; def self.call = L_kernel_cls.kernel_cls; end
class L_kernel_mod; def self.kernel_mod = :own; end
class Module; def call_kernel_mod = L_kernel_mod.kernel_mod; end
class C_kernel_mod; def self.call = call_kernel_mod; end
class L_top_top; def self.top_top = :own; end
def call_top_top = L_top_top.top_top
class L_top_cls; def self.top_cls = :own; end
class C_top_cls; def self.call = L_top_cls.top_cls; end
class L_top_mod; def self.top_mod = :own; end
class Module; def call_top_mod = L_top_mod.top_mod; end
class C_top_mod; def self.call = call_top_mod; end
class L_class_top; def self.class_top = :own; end
def call_class_top = L_class_top.class_top
class L_class_cls; def self.class_cls = :own; end
class C_class_cls; def self.call = L_class_cls.class_cls; end
class L_class_mod; def self.class_mod = :own; end
class Module; def call_class_mod = L_class_mod.class_mod; end
class C_class_mod; def self.call = call_class_mod; end
class L_basicobject_cls; def self.basicobject_cls = :own; end
class C_basicobject_cls; def self.call = L_basicobject_cls.basicobject_cls; end

p [call_module_top, L_module_top.module_top]
p [C_module_cls.call, L_module_cls.module_cls]
p [C_module_mod.call, L_module_mod.module_mod]
p [call_object_top, L_object_top.object_top]
p [C_object_cls.call, L_object_cls.object_cls]
p [C_object_mod.call, L_object_mod.object_mod]
p [call_kernel_top, L_kernel_top.kernel_top]
p [C_kernel_cls.call, L_kernel_cls.kernel_cls]
p [C_kernel_mod.call, L_kernel_mod.kernel_mod]
p [call_top_top, L_top_top.top_top]
p [C_top_cls.call, L_top_cls.top_cls]
p [C_top_mod.call, L_top_mod.top_mod]
p [call_class_top, L_class_top.class_top]
p [C_class_cls.call, L_class_cls.class_cls]
p [C_class_mod.call, L_class_mod.class_mod]
p [C_basicobject_cls.call, L_basicobject_cls.basicobject_cls]

class L_module_top; def self.module_top = :reopened; end
class L_module_cls; def self.module_cls = :reopened; end
class L_module_mod; def self.module_mod = :reopened; end
class L_object_top; def self.object_top = :reopened; end
class L_object_cls; def self.object_cls = :reopened; end
class L_object_mod; def self.object_mod = :reopened; end
class L_kernel_top; def self.kernel_top = :reopened; end
class L_kernel_cls; def self.kernel_cls = :reopened; end
class L_kernel_mod; def self.kernel_mod = :reopened; end
class L_top_top; def self.top_top = :reopened; end
class L_top_cls; def self.top_cls = :reopened; end
class L_top_mod; def self.top_mod = :reopened; end
class L_class_top; def self.class_top = :reopened; end
class L_class_cls; def self.class_cls = :reopened; end
class L_class_mod; def self.class_mod = :reopened; end
class L_basicobject_cls; def self.basicobject_cls = :reopened; end
p [call_module_top, L_module_top.module_top]
p [C_module_cls.call, L_module_cls.module_cls]
p [C_module_mod.call, L_module_mod.module_mod]
p [call_object_top, L_object_top.object_top]
p [C_object_cls.call, L_object_cls.object_cls]
p [C_object_mod.call, L_object_mod.object_mod]
p [call_kernel_top, L_kernel_top.kernel_top]
p [C_kernel_cls.call, L_kernel_cls.kernel_cls]
p [C_kernel_mod.call, L_kernel_mod.kernel_mod]
p [call_top_top, L_top_top.top_top]
p [C_top_cls.call, L_top_cls.top_cls]
p [C_top_mod.call, L_top_mod.top_mod]
p [call_class_top, L_class_top.class_top]
p [C_class_cls.call, L_class_cls.class_cls]
p [C_class_mod.call, L_class_mod.class_mod]
p [C_basicobject_cls.call, L_basicobject_cls.basicobject_cls]
