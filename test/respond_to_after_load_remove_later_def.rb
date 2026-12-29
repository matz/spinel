# respond_to? after a remove_method that ran at load, before a later def of the same name
class Object; def foo = 2; remove_method :foo; end
class C; end
p C.new.respond_to?(:foo)
p C.new.respond_to?(:foo, true)
begin
  C.new.foo
rescue NoMethodError => e
  p e.name
end
class Object; def foo = 1; end
p C.new.respond_to?(:foo)
p C.new.foo
class C; def foo = 3; undef_method :foo; end
p C.new.respond_to?(:foo)

class A; def bar = 2; remove_method :bar; end
class B < A; end
p B.new.respond_to?(:bar)
class A; def bar = 1; end
p B.new.respond_to?(:bar), B.new.bar
class B; def bar = 3; undef_method :bar; end
p B.new.respond_to?(:bar)

module M; def baz = 2; remove_method :baz; end
class K; include M; end
p K.new.respond_to?(:baz)
module M; def baz = 1; end
p K.new.respond_to?(:baz)
class K; def baz = 3; undef_method :baz; end
p K.new.respond_to?(:baz)
