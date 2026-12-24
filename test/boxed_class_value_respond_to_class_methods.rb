class Foo; end
p Foo.respond_to?(:new)
p Foo.respond_to?(:allocate)
k = [Foo, 1][0]
p k.respond_to?(:new)
p k.respond_to?(:name)
p k.respond_to?(:instance_methods)
