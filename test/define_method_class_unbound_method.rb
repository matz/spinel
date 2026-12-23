# define_method(:m, A.instance_method(:x)) in a class body, A a class of the program: m runs A's x on an instance
# of A or a class under it, and out of them the call raises TypeError, as CRuby binds the UnboundMethod.
class A
  def initialize = @v = 1
  def foo = [:A, @v, self.class]
  def twice(x) = x * 2
end
class B < A
end
class C < B
  def foo = :C
  define_method(:bar, A.instance_method(:foo))
  define_method(:dbl, A.instance_method(:twice))
  define_method("str", A.instance_method(:foo))
end
class A
  define_method(:same, A.instance_method(:twice))
end
p C.new.bar, C.new.foo, C.new.dbl(4), C.new.str, A.new.same(5)
class D
  begin
    define_method(:baz, A.instance_method(:foo))
  rescue TypeError => e
    p [e.class, e.message]
  end
  define_method(:qux, A.instance_method(:foo)) rescue p $!
end
p D.new.respond_to?(:baz), D.new.respond_to?(:qux)
