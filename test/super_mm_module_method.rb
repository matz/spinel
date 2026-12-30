# A super in a module's method that no method above answers runs the method_missing of the class that has the module
module Plug
  def run(x) = super
  def two(x) = super(x, 2)
  def kw(x, k: 1, **o) = super
  def blk(x) = super(x) { |y| y + 1 }
  def twice(x) = [super, super()]
end
class Top
  def method_missing(n, *a, &b) = [:top, n, a, b&.call(1)]
  def respond_to_missing?(*) = true
  def self.method_missing(n, *a, **k) = [:ctop, n, a, k]
end
class A < Top
  include Plug
  extend Plug
end
class C
  include Plug
  def method_missing(n, *a) = [:c, n, a]
end
class P < Top
  prepend Plug
end
class D
  include Plug
end
class E
  include Plug
  def run(x) = [:e, super]
  def method_missing(n, *a) = [:emm, n, a]
end
class W
  def run(x) = [:w, x]
end
class X < W
  include Plug
  def method_missing(n, *a) = [:xmm, n, a]
end
p A.new.run(1), C.new.run(2), A.new.two(1), A.new.kw(1, k: 2, z: 3), A.new.blk(4), A.new.twice(5)
p A.run(1), A.two(1), A.kw(1, z: 3), A.twice(5)
p C.new.two(1), C.new.kw(1), P.new.run(3), E.new.run(6), X.new.run(7), X.new.two(8)
def err(o)
  o.run(3)
rescue NoMethodError => e
  e.message
end
p err(D.new), err(D)
class G; def method_missing(n, *a) = [:gmm, n, a]; end
o = G.new
o.extend(Plug)
p o.run(9)
[A.new, C.new, E.new, A].each { |r| p r.two(0) }
