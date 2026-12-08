# A respond_to? the program gives Object, Kernel or a module Object includes
# answers `|| super` for the receiver's own methods, private ones with a true
# include_all, and a builtin value's methods, as CRuby's does.
class Object
  def respond_to?(s, *) = s == :zz || super
end

class P
  def hi = 1
  def a1 = respond_to?(:zz)
  def a2(n) = respond_to?(n)
  def a3 = respond_to?("zz")
  def a4 = respond_to?(:hi)
  def a5 = respond_to?(:nope)
  def a6 = respond_to?(["hi", 1].first)
  def a7 = respond_to?(:hi, true)
  def a8 = respond_to?(:sec)
  def a9 = respond_to?(:sec, true)
  private def sec = 2
end

class Q < P
  def own = 3
  def b1 = respond_to?(:own)
  def b2 = respond_to?(:hi)
  def b3 = respond_to?(:sec, true)
end

x = P.new
p x.a1, x.a2(:zz), x.a2(:hi), x.a2(:nope), x.a3, x.a4, x.a5, x.a6, x.a7, x.a8, x.a9
q = Q.new
p q.b1, q.b2, q.b3, q.a4
p x.respond_to?(:zz), x.respond_to?(:hi), x.respond_to?(:nope), x.respond_to?(:sec), x.respond_to?(:sec, true)
y = [x, 1].first
z = [1, x].first
p y.respond_to?(:zz), y.respond_to?(:hi), z.respond_to?(:zz), z.respond_to?(:succ), z.respond_to?(:hi)
p 5.respond_to?(:zz), 5.respond_to?(:succ), "s".respond_to?(:upcase), nil.respond_to?(:zz)
