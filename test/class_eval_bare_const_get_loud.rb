class Foo; end
Foo.class_eval { p const_get(:Object) }
