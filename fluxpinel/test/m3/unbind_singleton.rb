# UnboundMethod#bind and bind_call: a singleton method, a module method, a class method and the arity
def t; l = caller_locations(1,1)[0].lineno; r = yield; puts "#{l}: #{r.inspect.gsub(/0x\h+/, "0xX")}"; rescue Exception => e; puts "#{l}: #{e.class}: #{e.message.gsub(/0x\h+/, "0xX")}"; end
o = Object.new
def o.hi = 1
class K; def foo = :foo; end
class K2 < K; def foo = :foo2; end
class Other; end
module Mo; def mm = :mm; end
class Inc; include Mo; end
t { o.method(:hi).unbind.bind(Object.new) }
t { o.method(:hi).unbind.bind(o).call }
t { o.method(:hi).unbind.bind_call(Object.new) }
t { o.method(:hi).unbind.bind_call(o) }
t { o.method(:hi).unbind.inspect.sub(/#<Object:0x\h+>/, "OBJ") }
t { o.method(:hi).unbind.class }
t { o.singleton_class.instance_method(:hi).bind(Object.new) }
t { o.singleton_class.instance_method(:hi).bind(o).call }
t { o.singleton_class.instance_method(:hi).bind_call(o) }
t { o.singleton_class.instance_method(:hi).bind_call(Object.new) }
t { o.singleton_class.instance_method(:hi).inspect }
t { K.instance_method(:foo).bind(Other.new) }
t { K.instance_method(:foo).bind(K.new).call }
t { K.instance_method(:foo).bind(K2.new).call }
t { K2.instance_method(:foo).bind(K.new) }
t { K.instance_method(:foo).bind_call(Other.new) }
t { K.instance_method(:foo).bind_call(3) }
t { K.instance_method(:foo).bind(nil) }
t { Mo.instance_method(:mm).bind(Other.new).call }
t { Mo.instance_method(:mm).bind(3).call }
t { Mo.instance_method(:mm).bind_call(Object.new) }
t { Mo.instance_method(:mm).bind_call(nil) }
t { Kernel.instance_method(:class).bind(3).call }
t { Kernel.instance_method(:frozen?).bind_call(Object.new) }
t { Object.instance_method(:to_s).bind(3).call.class }
t { Integer.instance_method(:to_s).bind(3).call }
t { Integer.instance_method(:to_s).bind("x") }
t { Integer.instance_method(:+).bind_call("x", 1) }
t { Array.instance_method(:size).bind_call({}) }
t { Array.instance_method(:size).bind_call([1, 2]) }
t { String.instance_method(:upcase).bind_call(:a) }
t { Comparable.instance_method(:clamp).bind_call(5, 1, 3) }
t { K.method(:new).unbind.bind(K).call.class }
class K; def self.cm = :cm; end
class K2; end
t { K.method(:cm).unbind.bind(K2).call }
t { K.method(:cm).unbind.bind(Other) }
t { K.method(:cm).unbind.bind_call(K2) }
t { K.method(:cm).unbind.bind(Object.new) }
t { o.method(:hi).unbind.bind(o.clone).call }
t { o.method(:hi).unbind.bind(o.dup) }
t { o.method(:hi).unbind.bind(Object.new.tap { |x| def x.hi = 2 }) }
t { o2 = Object.new; def o2.hi = 2; o.method(:hi).unbind.bind(o2) }
t { sc = o.singleton_class; sc.instance_method(:hi).bind(sc.allocate) }
t { Mo.instance_method(:mm).bind(Inc.new).call }
t { Mo.instance_method(:mm).bind(Inc.new).receiver.class }
t { K.instance_method(:foo).bind(K.new).receiver.class }
t { K.instance_method(:foo).bind(K.new).unbind.class }
t { K.instance_method(:foo).bind(Other.new) rescue $!.message }
t { m = o.method(:hi); m.unbind.bind(Object.new) }
t { class << o; def two = 2; end; o.method(:two).unbind.bind(Object.new) }
t { o.method(:two).unbind.bind_call(o) }
t { def o.q(a) = a; o.method(:q).unbind.bind_call(Object.new, 1) }
t { K.new.method(:foo).unbind.bind(Other.new) }
t { K.new.method(:foo).unbind.bind(K2.new).call }
t { Object.new.method(:hi) }
t { K.instance_method(:foo).bind }
t { K.instance_method(:foo).bind_call }
class K3 < K2; end
t { K.method(:cm).unbind.bind(K3).call }
t { K2.method(:cm).unbind.bind(K).call }
t { K2.method(:cm).unbind.bind(K3).call }
module Ms; def self.sm = :sm; end
t { Ms.method(:sm).unbind.bind(Ms).call }
t { Ms.method(:sm).unbind.bind(Mo) }
t { K.singleton_class.instance_method(:cm).bind(K3).call }
class Kx; extend Mo; def self.cm = :cm; end
class KxS < Kx; end
t { Kx.method(:mm).unbind.bind(Inc.new).call }
t { Kx.method(:mm).unbind.bind(Kx).call }
t { Kx.method(:cm).unbind.bind(Kx).unbind.bind(Kx).call }
t { Kx.method(:cm).unbind.bind(Kx).unbind.bind(Kx.new) }
t { Kx.method(:cm).unbind.bind(Kx).unbind.bind(KxS).call }
class IncS; include Ms; end
t { Ms.method(:sm).unbind.bind(IncS) }
t { Range.singleton_class.new(1, 2) }
t { Class.singleton_class.new }
t { Range.singleton_class.allocate }
t { Range.new(1, 2) }
c = o.clone
t { c.method(:hi).unbind.bind(c).call }
t { o.method(:hi).unbind.bind(o.clone) }
t { c.method(:hi).unbind.bind_call(c) }
t { o.method(:hi).unbind.bind(c) }
t { c.singleton_class.instance_method(:hi).bind(c).call }
t { c.singleton_class.instance_method(:hi).bind(o) }
t { o.singleton_class.instance_method(:hi).bind(c) }
t { c.singleton_class.public_instance_method(:hi).bind_call(c) }
t { c.method(:hi).owner == c.singleton_class }
t { c.method(:hi).unbind.bind(c).unbind.bind(o) }
t { o.singleton_class.instance_method(:frozen?).bind(c).call }
t { o.singleton_class.instance_method(:to_s).bind(c).class }
kq = K.new
def kq.sg = :sg
kc = kq.clone
t { kq.singleton_class.instance_method(:foo).bind(K2.new).call }
t { kc.singleton_class.instance_method(:foo).bind(Other.new) }
t { kc.singleton_class.instance_method(:sg).bind(kc).call }
t { kq.singleton_class.instance_method(:sg).bind(kc) }
c2 = c.clone
def c2.x = 9
t { c2.method(:hi).unbind.bind(c2).call }
t { c.method(:hi).unbind.bind(c2) }
t { c2.method(:x).unbind.bind(c) }
# a builtin method bound to a receiver that defines the name: the builtin runs
y = Object.new
def y.frozen? = :wrong
t { o.singleton_class.instance_method(:frozen?).bind_call(y) }
t { Kernel.instance_method(:frozen?).bind(y).call }
class R
  include Comparable
  attr_reader :v
  def initialize(v) = @v = v
  def <=>(other) = v <=> (other.is_a?(R) ? other.v : other)
  def clamp(a, b) = :wrong
  def between?(a, b) = :wrong
  def to_s = "wrong"
  def inspect = "wrong"
  def class = :wrong
end
r = R.new(5)
t { Comparable.instance_method(:clamp).bind_call(r, 1, 3) }
t { Comparable.instance_method(:clamp).bind(r).call(1, 9).v }
t { Comparable.instance_method(:between?).bind_call(r, 1, 9) }
t { Kernel.instance_method(:class).bind_call(r) }
t { Kernel.instance_method(:to_s).bind_call(r) }
t { Kernel.instance_method(:inspect).bind_call(r) }
class S2 < String; def upcase = "wrong"; def to_s = "wrong"; end
t { String.instance_method(:upcase).bind_call(S2.new("ab")) }
t { String.instance_method(:to_s).bind(S2.new("ab")).call }
class A2 < Array; def size = -1; def inspect = "wrong"; end
t { Array.instance_method(:size).bind_call(A2.new([1, 2])) }
t { Array.instance_method(:inspect).bind_call(A2.new([1, 2])) }
class KC; def self.name = "wrong"; end
t { Module.instance_method(:name).bind_call(KC) }
z = Object.new
zm = z.method(:frozen?)
def z.frozen? = :late
t { zm.call }
t { zm.unbind.bind(z).call }
