# Where a reopened Object's method is taken away (undef_method, remove_method,
# Kernel's undef) or a subclass word changes it, a subclass's method_defined?
# and instance_methods do not list it from Object's table.
class Foo; end
class Object; def a7; end; end
class Object; undef_method :a7; end
p Foo.instance_methods.include?(:a7), Foo.new.methods.include?(:a7), Foo.public_instance_methods.include?(:a7)
p Foo.method_defined?(:a7)

class Object; def gone; end; end
class Object; remove_method :gone; end
p Foo.method_defined?(:gone), Foo.instance_methods.include?(:gone)

module Kernel; def kq; end; end
module Kernel; undef_method :kq; end
p Foo.instance_methods.include?(:kq)

class BasicObject; def bz; end; end
class BasicObject; undef_method :bz; end
p Foo.instance_methods.include?(:bz), Foo.method_defined?(:bz)

class Object; def v; end; private :v; end
p Foo.private_instance_methods.include?(:v)
class Foo; private :v; end
p Foo.private_instance_methods.include?(:v)
