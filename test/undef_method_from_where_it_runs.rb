# An undef_method takes a method away from where it runs, not before: a call
# ahead of it answers, one after it raises NoMethodError. A builtin's method
# on a builtin subclass's instance is taken away too.
class Parent < String; end
p Parent.new("a").concat("x")
class Parent
  undef_method :concat
end
begin
  Parent.new("a").concat("y")
  p :no_raise
rescue NoMethodError => e
  p e.message
end
class A; def f = 1; end
class B < A; end
p B.new.f
class B; undef_method :f; end
begin
  B.new.f
  p :no_raise
rescue NoMethodError => e
  p e.message
end
class Q < String; undef_method :upcase; end
begin
  Q.new("a").upcase
  p :no_raise
rescue NoMethodError => e
  p e.message
end
