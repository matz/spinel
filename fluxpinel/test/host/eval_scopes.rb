# Fluxpinel.eval_with with the scope String of a place of the kernel
# (FxKernel.scoped of test/kernel/app.rb): the code reads a constant from
# each class of the String, the last one first. Object is a scope when
# another path comes with it, and "Object" alone is the top level. Only
# make test-host runs this file.

TOKEN = :object
class Parent
  TOKEN = :parent
end
class Object
  class Child < Parent
  end
end
module Around
  TOKEN = :around
  String = :around
  module Inner
  end
end

read = "[TOKEN, n, Module.nesting]"
# a class body in a body of Object: Object comes before the superclass
p FxKernel.scoped("Object Object::Child", read, 1)
p FxKernel.scoped("Object::Child", read, 2)
# a body of Object in a module: Object comes before the module
p FxKernel.scoped("Around Object", read, 3)
p FxKernel.scoped("Around Object", "String", 4)
p FxKernel.scoped("Around Around::Inner", read, 5)
p FxKernel.scoped("Around Around::Inner", "String", 6)
# the top level
p FxKernel.scoped("Object", "[TOKEN, n, String]", 7)
# the code has the locals of the place and no other one
p FxKernel.scoped("Around Around::Inner", "local_variables", 7), FxKernel.scoped("Object", "local_variables", 7)
# a def of the code is a public method of the last class, as a def in a
# method body is
FxKernel.scoped("Around Around::Inner", "def from_inner = TOKEN", 8)
FxKernel.scoped("Around Object", "def from_object = TOKEN", 8)
FxKernel.scoped("Object", "def from_top = TOKEN", 8)
p Around::Inner.instance_methods(false), Around.instance_methods(false), FxKernel.singleton_methods.grep(/from_/)
p %i[from_object from_top].map { |name| Object.public_method_defined?(name) }
p Object.new.extend(Around::Inner).from_inner, from_object, from_top

begin
  FxKernel.scoped("Around Missing", read, 9)
rescue NameError => e
  p e.class
end
