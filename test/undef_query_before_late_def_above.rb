# respond_to? and its kin ahead of a class's later undef, where the class above
# defines the method later still, or removed it at load
class A; end
class B < A; end
p B.new.respond_to?(:x), B.method_defined?(:x)
def ask(o) = o.respond_to?(:x)
p ask(B.new)
class A; def x = 1; end
b = B.new
p b.respond_to?(:x), B.method_defined?(:x), ask(b), defined?(b.x)
class B; undef_method :x; end
p b.respond_to?(:x), B.method_defined?(:x), ask(b), defined?(b.x)

class C; def bar = 2; remove_method :bar; end
class D < C; end
p D.new.respond_to?(:bar)
class C; def bar = 1; end
p D.new.respond_to?(:bar), D.new.bar
class D; def bar = 3; undef_method :bar; end
p D.new.respond_to?(:bar)
