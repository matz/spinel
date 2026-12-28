# A method that calls a Kernel function, or a method of its own class, by a name
# its class or a subclass undefines: before the call, after it, and where a
# subclass defines the name again.
class Base; def f(x) = puts(x); end
class Late < Base; end
Late.new.f(1)
Base.new.f(3)
class Late; undef_method :puts; end
class Early < Base; undef_method :puts; end
begin
  Early.new.f(4)
rescue NoMethodError => e
  p e.class
end
class Base2; def f = (block_given? ? yield : 0); end
class Late2 < Base2
  p new.f { 5 }
  undef_method :block_given?
end
p Base2.new.f { 6 }
class K
  undef_method :format
  def f(x) = format("%d", x)
end
class L < K
  def format(a, b) = "L#{b}"
end
class L2 < K; end
p L.new.format(1, 2)
p L.new.f(7)
[K, L2].each do |k|
  p k.new.f(1)
rescue NoMethodError => e
  p e.class, e.name
end
class K3
  undef_method :puts
  def f(x) = puts(x)
  def g = 1
end
class L3 < K3
  def puts(x) = print("L", x, "\n")
end
L3.new.f(1)
p L3.new.g, K3.new.g
begin
  K3.new.f(2)
rescue NoMethodError => e
  p e.name
end
class K5
  undef_method :block_given?
  def f = block_given? ? 1 : 2
end
class L5 < K5
  def block_given? = true
end
p L5.new.f
begin
  K5.new.f { 1 }
rescue NoMethodError => e
  p e.name
end
class M
  def foo(x) = [:k, x]
end
class M2 < M
  undef_method :foo
  def f(x) = self.foo(x)
  def g(x) = foo(x)
end
class N < M2
  def foo(x) = [:l, x]
end
p N.new.f(1)
p N.new.g(2)
begin
  M2.new.f(1)
rescue NoMethodError => e
  p e.message
end
begin
  M2.new.g(1)
rescue NoMethodError => e
  p e.message
end
puts "end"
