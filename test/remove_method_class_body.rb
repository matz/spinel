# remove_method in a class body takes the class's own method away from where
# it runs: a call before it answers, one after it reaches the superclass's
# (or a builtin's) or raises NoMethodError, respond_to? and instance_methods
# follow it, and removing a name the class has no method of raises NameError.
class A; def f = 1; end
class B < A; def f = 2; end
p B.new.f
class B; remove_method :f; end
p B.new.f
class C; def g = 3; end
p C.new.g
class C; remove_method :g; end
begin
  C.new.g
rescue NoMethodError => e
  p e.message
end
p C.new.respond_to?(:g), B.instance_methods(false).include?(:f)
class D < String; def upcase = "mine"; end
p D.new("a").upcase
class D; remove_method :upcase; end
class A; def f = 1; end
class B < A; def f = 2; def h = 0; end
class B; remove_method :f; end
p B.instance_methods(false)
class Q; def x = 1; def y = 2; end
class Q; undef_method :x; end
p Q.instance_methods(false)
begin
  class E; remove_method :nope; end
rescue NameError => e
  p e.class, e.message
end
class F; def a = 1; end
class G < F; end
begin
  class G; remove_method :a; end
rescue NameError => e
  p e.message
end
