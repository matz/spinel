# super_method is nil until a class above has the method.
class P; end
class C < P; def read = :c; end
class D < C; def read = :d; end
top = C.new.method(:read)
s = top.super_method
p s.nil?
d = D.new.method(:read)
p d.super_method.call, d.super_method.super_method.nil?
class P; def read(x = 1) = [:new, x]; end
p top.super_method.call(2)
p s.nil?
p d.super_method.super_method.call
p top.super_method.owner, top.super_method.arity
class E < C; def self.k = 1; def read = super; end
p E.new.read
begin; p s.call; rescue NoMethodError => e; p e.class; end
