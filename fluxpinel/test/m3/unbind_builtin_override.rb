# A builtin method bound to a receiver that defines the name runs the builtin: Kernel#hash, Comparable#==, Enumerable's select, the to_s and the equalities of a subclass of Array or Hash, BasicObject#!=, tap, extend and define_singleton_method
class KK; def hash = 42; end
kk = KK.new
r = Kernel.instance_method(:hash).bind_call(kk)
p r.class, r == 42
p Object.instance_method(:hash).bind(kk).call == 42
class Cmp
  include Comparable
  attr_reader :v
  def initialize(v) = @v = v
  def <=>(o) = v <=> o.v
  def ==(o) = :mine
  def select = :mine
end
a = Cmp.new(1); b = Cmp.new(1)
p Comparable.instance_method(:==).bind_call(a, b)
p Comparable.instance_method(:clamp).bind_call(Cmp.new(5), Cmp.new(1), Cmp.new(3)).v
p Cmp.new(2).method(:==).unbind.bind(a).call(b)
class En; include Enumerable; def each; yield 1; yield 2; end; def select = :mine; end
p Enumerable.instance_method(:select).bind_call(En.new) { |x| x > 1 }
p Enumerable.instance_method(:map).bind_call(En.new) { |x| x * 2 }
class A2 < Array
  def to_s = "mine"
  def ==(o) = :mine
  def !=(o) = :mine
  def eql?(o) = :mine
end
x = A2.new([1, 2]); y = A2.new([1, 2])
p Array.instance_method(:to_s).bind_call(x)
p Array.instance_method(:==).bind_call(x, y)
p Array.instance_method(:!=).bind_call(x, y) rescue p $!.class
p Array.instance_method(:eql?).bind_call(x, y)
class H2 < Hash
  def to_s = "mine"
  def ==(o) = :mine
  def eql?(o) = :mine
end
h = H2.new; h[1] = 2; g = H2.new; g[1] = 2
p Hash.instance_method(:to_s).bind_call(h)
p Hash.instance_method(:==).bind_call(h, g)
p Hash.instance_method(:eql?).bind_call(h, g)
class Ex < StandardError
  def ==(o) = true
  def !=(o) = :mine
end
e = Ex.new("a"); f = Ex.new("b")
p Exception.instance_method(:!=).bind_call(e, f) rescue p $!.class
p BasicObject.instance_method(:!=).bind_call(e, f)
class T
  def tap = :mine
  def extend(*) = :mine
  def define_singleton_method(*) = :mine
  def singleton_method(*) = :mine
end
t = T.new
begin; p Kernel.instance_method(:tap).bind_call(t); rescue LocalJumpError => e; p e.class; end
p Kernel.instance_method(:tap).bind_call(t) { |x| 5 }.class
m = Module.new { def hi = 1 }
p Kernel.instance_method(:extend).bind_call(t, m).equal?(t)
p t.hi
p t.zz rescue p $!.class

class Zf
  include Comparable
  def initialize(r) = @r = r
  def <=>(o) = @r
  def ==(o) = :mine
end
p Comparable.instance_method(:==).bind_call(Zf.new(0.0), Zf.new(1))
p Comparable.instance_method(:==).bind_call(Zf.new(0.5), Zf.new(1))
p Comparable.instance_method(:==).bind_call(Zf.new(nil), Zf.new(1))
begin
  Comparable.instance_method(:==).bind_call(Zf.new("x"), Zf.new(1))
rescue ArgumentError => e
  puts e.message
end
class Conv
  def to_ary = [1, 2]
  def to_hash = { 1 => 2 }
  def ==(o) = :conv
end
class A3 < Array; def ==(o) = :mine; end
class H3 < Hash; def ==(o) = :mine; end
p Array.instance_method(:==).bind_call(A3.new([1, 2]), Conv.new)
p Hash.instance_method(:==).bind_call(H3.new, Conv.new)
p Array.instance_method(:==).bind_call(A3.new([1, 2]), Object.new)
