# A method that a reopened Object defines is inherited by every class under
# Object: method_defined? and instance_methods on such a class see it, as
# Object's own query would at the same point of the run.
class Foo; end
class Bar < Foo; end
module Mixed; end
class Blank < BasicObject; end

p Foo.method_defined?(:late), Foo.instance_methods.include?(:late)

class Object
  def late = 1
  def shared = 2
  def cond_yes; end if ARGV.empty?
  def cond_no; end if ARGV.size > 5
  protected def prot = 3
end

p Foo.method_defined?(:late), Foo.instance_methods.include?(:late)
p Bar.method_defined?(:late), Bar.public_method_defined?(:late), Bar.instance_methods.include?(:late)
p String.method_defined?(:late), Integer.public_method_defined?(:late)
p Foo.method_defined?(:late, false), Foo.instance_methods(false).include?(:late)
p Mixed.method_defined?(:late), Mixed.instance_methods.include?(:late)
p Blank.method_defined?(:late), Blank.instance_methods.include?(:late)
p Foo.method_defined?(:cond_yes), Foo.instance_methods.include?(:cond_yes)
p Foo.method_defined?(:cond_no), Foo.instance_methods.include?(:cond_no)
p Foo.method_defined?(:prot), Foo.public_method_defined?(:prot), Foo.protected_instance_methods.include?(:prot)

class Foo; private :shared; end
p Foo.method_defined?(:shared), Foo.private_method_defined?(:shared), Foo.instance_methods.include?(:shared)

class Object; private :late; end
p Bar.method_defined?(:late), Bar.private_method_defined?(:late), Bar.instance_methods.include?(:late)

def define_later
  Object.class_eval { def later = 4 }
end
p Foo.method_defined?(:later), Foo.instance_methods.include?(:later)
define_later
p Foo.method_defined?(:later), Foo.instance_methods.include?(:later)

def top = 5
class Object; public :top; end
p Foo.public_method_defined?(:top), Foo.instance_methods.include?(:top)
