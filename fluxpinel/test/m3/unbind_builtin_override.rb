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

# Kernel#hash and tap through the singleton class of an object of the program
class V; end
vx = V.new
vy = V.new
def vy.hash = :wrong
def vy.tap = :wrong
p vx.singleton_class.instance_method(:hash).bind_call(vy).class
p vx.singleton_class.instance_method(:hash).bind(vy).call.class
p vx.singleton_class.instance_method(:tap).bind_call(vy) { |o| 1 }.equal?(vy)

# a private to_ary or to_hash does not hand == to the argument
class PrivConv
  def ==(o) = true
  private
  def to_ary = [1, 2]
  def to_hash = {}
end
p Array.instance_method(:==).bind_call(A3.new([1, 2]), PrivConv.new)
p Hash.instance_method(:==).bind_call(H3.new, PrivConv.new)

# Hash#eql? and Array#eql?: the key mode, and the same NaN
class A4 < Array; def eql?(o) = :mine; end
class H4 < Hash; def eql?(o) = :mine; end
ih = H4.new
ih.compare_by_identity
ih[:k] = 1
ic = {}.compare_by_identity
ic[:k] = 1
p Hash.instance_method(:eql?).bind_call(ih, { k: 1 })
p Hash.instance_method(:eql?).bind_call(ih, ic)
p Hash.instance_method(:eql?).bind_call(H4.new.compare_by_identity, {})
nan = Float::NAN
nh = H4.new
nh[:k] = nan
p Array.instance_method(:eql?).bind_call(A4.new([nan]), [nan])
p Hash.instance_method(:eql?).bind_call(nh, { k: nan })
p Array.instance_method(:eql?).bind_call(A4.new([1]), [1.0])

# Hash#eql? with a hash and an eql? of the program that empty the Hashes
class EmptyingKey
  attr_accessor :h
  def initialize(n) = @n = n
  def hash = (@h&.clear; 8.times { |i| "junk#{i}" * 9 }; @n.hash)
  def eql?(o) = o.is_a?(EmptyingKey)
end
eh = H4.new
ek = EmptyingKey.new(1)
eh[ek] = "v" + "alue" * 9
eo = { EmptyingKey.new(1) => "v" + "alue" * 9 }
ek.h = eh
p Hash.instance_method(:eql?).bind_call(eh, eo)
p eh.size
class EmptyingValue
  attr_accessor :h
  def eql?(o) = (@h&.clear; 8.times { |i| "junk#{i}" * 9 }; true)
  def hash = 1
end
vh = H4.new
vh[:k] = EmptyingValue.new
vo = { k: EmptyingValue.new }
vh[:k].h = vo
p Hash.instance_method(:eql?).bind_call(vh, vo)
p vo.size

# a method of Enumerable bound to an object whose class defines each
class EachOnly
  def each = (yield 1; yield 2)
  def select = :mine
end
p Enumerable.instance_method(:select).bind_call(EachOnly.new) { |x| x > 1 }
p Enumerable.instance_method(:map).bind_call(EachOnly.new) { |x| x * 2 }
p Enumerable.instance_method(:first).bind(EachOnly.new).call
class EachArray < Array
  def each = yield(:from_each)
  def select = :mine
end
p Enumerable.instance_method(:select).bind_call(EachArray.new([:stored])) { true }
p Enumerable.instance_method(:to_a).bind_call(EachArray.new([:stored]))

# Kernel#to_s and String#to_s of an instance of a subclass of String
class S4 < String; def to_s = "over"; end
s4 = S4.new("payload")
p Kernel.instance_method(:to_s).bind_call(s4).start_with?("#<S4:0x")
p Object.instance_method(:to_s).bind_call(s4).start_with?("#<S4:0x")
p String.instance_method(:to_s).bind_call(s4)
class A5 < Array; def to_s = "over"; end
p Kernel.instance_method(:to_s).bind_call(A5.new([1])).start_with?("#<A5:0x")
p Array.instance_method(:to_s).bind_call(A5.new([1]))

# Object#to_s past a singleton class of the object
s5 = S4.new("y")
def s5.to_s = "sing"
p Object.instance_method(:to_s).bind(s5).call.sub(/0x\h+/, "X")
a6 = [1]
def a6.to_s = "sing"
p Kernel.instance_method(:to_s).bind(a6).call.sub(/0x\h+/, "X")
h6 = {}
def h6.to_s = "sing"
p Kernel.instance_method(:to_s).bind(h6).call.sub(/0x\h+/, "X")

# a method of Enumerable that answers an Enumerator with no block
class EachTens < Array
  def each = super { |x| yield x * 10 }
end
p Enumerable.instance_method(:each_slice).bind(EachTens[3, 1, 2]).call(2).to_a
p((Enumerable.instance_method(:each_slice).bind(EachOnly.new).call(2).to_a rescue $!.class))
p((Enumerable.instance_method(:each_with_index).bind(EachOnly.new).call.to_a rescue $!.class))
p Enumerable.instance_method(:each_slice).bind(EachOnly.new).call(1) { |x| x }.nil?
class EachMixed
  include Enumerable
  def each = (yield 3; yield 1)
  def map = :mine
end
p Enumerable.instance_method(:each_slice).bind(EachMixed.new).call(1).to_a
p Enumerable.instance_method(:map).bind(EachMixed.new).call { _1 + 1 }

# with no block, a name that Array has goes to Array's method, over the storage
class EachPlus < Array
  def each = super { |x| yield x + 100 }
end
p Enumerable.instance_method(:map).bind(EachPlus[3, 1]).call.to_a
p Enumerable.instance_method(:select).bind(EachPlus[3, 1]).call.to_a
p Enumerable.instance_method(:reject).bind(EachPlus[3, 1]).call.to_a
p Enumerable.instance_method(:each_slice).bind(EachPlus[3, 1]).call(2).to_a
p Enumerable.instance_method(:map).bind(EachPlus[3, 1]).call { |x| x }
