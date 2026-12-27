# An alias or an undef in a class_eval block on a local that holds one class, read out of a literal
module M
  t = [1, self][1]
  t.module_eval do
    alias c to_s
  end
  def a = 1
end
class C
  extend M
end
p C.a
class K
  def z = 7
  def y = 8
end
t = [1, K][1]
t.class_eval do
  alias c z
  undef y
end
p K.new.c, K.new.respond_to?(:y)
h = { k: K }
u = h[:k]
u.class_eval do
  alias_method :d, :z
  def w = d + 1
end
p K.new.w
class Q
  me = self
  def a = 1
  me.class_eval { alias_method :b, :a; private :a }
end
p Q.new.b, Q.new.respond_to?(:a)
