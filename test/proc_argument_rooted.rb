# spinel: gc-stress
# A proc made in a call's arguments (`&lambda { }`, `&method(:m)`, a boxed
# value or a curry taken as a block) belongs to nothing but the call, and C
# evaluates the arguments beside it in any order. A class method's and a
# Method's call wrote it straight into the argument list, so the Array a rest
# parameter gathers could free it before the method had it. The call holds it
# in a rooted temp now, as an instance method's call did.
module M
  def self.y(*a, &b)
    $n = a.size
    $b = b if $n > 7
    return y(*a.take(2), &b) if $n > 5
    b.call(*a)
  end
  def self.kw(a, k: [1], &b)
    $b = b if $n > 7
    b.call(a, k)
  end
end
class Q
  def y(*a, &b)
    $n = a.size
    $b = b if $n > 7
    return y(*a.take(2), &b) if $n > 5
    b.call(*a)
  end
  def self.s(*a, &b) = new.y(*a, &b)
end
class R < Q
  def y(*a, &b) = super(*a.map(&:to_s), &lambda { |*x| [:super, *x] })
  def self.s(*a, &b) = super(*a, 8, &lambda { |*x| [:csuper, x.size] })
end
class S
  def initialize(*a, &b)
    @a = a
    @b = b
  end
  def go = @b.call(*@a)
end
class MM
  def method_missing(n, *a, &b)
    $b = b if $n > 7
    b.call(n, *a)
  end
  def respond_to_missing?(*) = true
end
def top(*a, &b)
  $n = a.size
  $b = b if $n > 7
  return top(*a.take(2), &b) if $n > 5
  b.call(*a)
end
$n = 0
k = 3
def meth(a, b) = [:meth, a, b]
p M.y(5, 6, &lambda { |a, b| a + b })
p M.y(5, 6, &lambda { |a, b| a + b + k })
p M.y("a" + k.to_s, [k], &lambda { |a, b| [a, b] })
p M.y("a" + k.to_s, [k], &method(:meth))
p M.y("a" + k.to_s, [k], &proc { |a, b| [b, a] })
p M.kw("a" + k.to_s, k: [k, 5], &lambda { |a, b| [b, a] })
p top("a" + k.to_s, [k], &lambda { |a, b| [a, b] })
p top("a" + k.to_s, [k], &method(:meth))
p Q.new.y("a" + k.to_s, [k], &lambda { |a, b| [a, b, k] })
p Q.s("a" + k.to_s, [k], &lambda { |a, b| [a, b, k] })
p R.new.y("a" + k.to_s, [k]) { 1 }
p R.s("a" + k.to_s, [k]) { 1 }
p S.new("a" + k.to_s, [k], &lambda { |a, b| [a, b, k] }).go
p MM.new.foo("a" + k.to_s, [k], &lambda { |a, b, c| [a, b, c, k] })
[Q.new, R.new].each { |o| p o.y("a" + k.to_s, [k], &lambda { |a, b| [a, b, k] }) }
[Q, M].each { |o| p o.y("a" + k.to_s, [k], &lambda { |a, b| [a, b, k] }) rescue p $!.class }
p M.send(:y, "a" + k.to_s, [k], &lambda { |a, b| [a, b, k] })
p Q.new.public_send(:y, "a" + k.to_s, [k], &lambda { |a, b| [a, b, k] })
mk = ->(z) { lambda { |a, b| [a, b, z] } }
p M.y("a" + k.to_s, [k], &mk.(7))
p Q.new.y("a" + k.to_s, [k], &mk.(7))
p top("a" + k.to_s, [k], &mk.(7))
p M.y("a" + k.to_s, [k], &[mk.(7), nil][0])
p top("a" + k.to_s, [k], &[mk.(7), nil][0])
p M.y("a" + k.to_s, [k], &lambda { |a, b| [a, b] }.curry)
m = M.method(:y)
p m.call("a" + k.to_s, [k], &lambda { |a, b| [a, b, k] })
p Q.new.method(:y).call("a" + k.to_s, [k], &lambda { |a, b| [a, b, k] })
