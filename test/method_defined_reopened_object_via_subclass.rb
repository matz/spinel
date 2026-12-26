class Object
  def pb = 3
end
def top = 4
class Foo; end
p Object.method_defined?(:pb), Object.private_method_defined?(:top)
p Foo.method_defined?(:pb), Foo.public_method_defined?(:pb), Foo.instance_methods.include?(:pb)
p Foo.private_method_defined?(:top), String.method_defined?(:pb), Integer.private_method_defined?(:top)
