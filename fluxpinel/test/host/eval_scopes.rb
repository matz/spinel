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

begin
  FxKernel.scoped("Around Missing", read, 9)
rescue NameError => e
  p e.class
end
