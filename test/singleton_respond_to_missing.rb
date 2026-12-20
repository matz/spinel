# An object's own respond_to_missing? (def o.respond_to_missing?, or one a class << o body makes) answers its
# respond_to? and lets method make a Method that runs its method_missing.
a = Object.new
def a.method_missing(m, *x) = m == :zz ? [:mm, *x] : super
def a.respond_to_missing?(m, priv = false) = m == :zz || (priv && m == :pv) || super
p a.respond_to?(:zz), a.respond_to?(:qq), a.respond_to?(:pv), a.respond_to?(:pv, true)
n = :zz
p a.respond_to?(n)
p a.method(:zz).call(1), a.public_method(:zz).call
p((a.method(:qq) rescue $!.class))
p a.zz(2)

class Pt
  def initialize(x) = @x = x
  def method_missing(m, *a) = m == :x ? @x : super
end
b = Pt.new(5)
class << b
  def respond_to_missing?(m, priv = false) = m == :x || super
end
p b.respond_to?(:x), b.method(:x).call
c = Pt.new(6)
p c.respond_to?(:x), (c.method(:x) rescue $!.class)
