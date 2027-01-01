# spinel: share
# Receiverless send/public_send/__send__ of operators and Struct/Data builtins
# across plain classes (typed and boxed args), custom equality, visibility,
# Struct/Data, BasicObject, top-level, class methods/bodies, and Array/Hash subclasses.

class Plain
  def eq(o) = send(:==, o)
  def ne(o) = send(:!=, o)
  def eqq(o) = send(:===, o)
  def sp(o) = send(:<=>, o)
  def eql_s(o) = send(:eql?, o)
  def equal_s(o) = send(:equal?, o)
  def bang = send(:!)
  def eq0 = send(:==)
  def eq2(x, y) = send(:==, x, y)
end

p1 = Plain.new
p2 = Plain.new
p [p1.eq(p1), p1.eq(p2), p1.ne(p1), p1.ne(p2), p1.eqq(p1), p1.eqq(p2), p1.sp(p1), p1.sp(p2), p1.bang]
p [p1.eql_s(p1), p1.eql_s(p2), p1.equal_s(p1), p1.equal_s(p2)]
p [(p1.eq0 rescue $!.class), (p1.eq2(1, 2) rescue $!.class)]

boxed = [p1, p2, 1, "x"]
p boxed.map { |x| p1.eq(x) }
p boxed.map { |x| p1.ne(x) }
p boxed.map { |x| p1.eqq(x) }
p boxed.map { |x| p1.sp(x) }

class CustomEq
  attr_reader :n
  def initialize(n) = @n = n
  def ==(o)
    return true if send(:equal?, o)
    o.is_a?(CustomEq) && n == o.n
  end
  def !=(o) = !send(:==, o)
  def ===(o) = send(:==, o)
  def check(o) = [send(:==, o), send(:!=, o), send(:===, o)]
end

c1, c2, c3 = CustomEq.new(1), CustomEq.new(1), CustomEq.new(2)
p [c1 == c1, c1 == c2, c1 != c2, c1 === c2, c1 == c3, c1 != c3, c1 === c3]
p c1.check(c2)
p c1.check(c3)
p c1.check(42)

class PrivOps
  attr_reader :n
  def initialize(n) = @n = n
  def eq_s(o) = send(:==, o)
  def eq_p(o) = public_send(:==, o)
  def lt_s(o) = send(:<, o)
  def lt_p(o) = public_send(:<, o)
  private
  def ==(o) = n == o.n
  def <(o) = n < o.n
end

po1, po2 = PrivOps.new(1), PrivOps.new(2)
p [po1.eq_s(PrivOps.new(1)), po1.lt_s(po2)]
p((po1.eq_p(po2) rescue $!.class))
p((po1.lt_p(po2) rescue $!.class))

S = Struct.new(:x, :y) do
  def eq(o) = send(:==, o)
  def ne(o) = send(:!=, o)
  def eql_s(o) = send(:eql?, o)
  def h = send(:to_h)
  def a = send(:to_a)
end
sa, sb, sc = S.new(1, 2), S.new(1, 2), S.new(1, 3)
p [sa.eq(sb), sa.eq(sc), sa.ne(sb), sa.ne(sc), sa.eql_s(sb), sa.eq(1), sa.ne(1)]
p [sa.h, sa.a]

D = Data.define(:x, :y) do
  def h = send(:to_h)
  def w(v) = send(:with, x: v)
end
da = D.new(1, 2)
p [da.h, da.w(9).x]

class Blank < BasicObject
  def eq(o) = __send__(:==, o)
  def ne(o) = __send__(:!=, o)
  def bang = __send__(:!)
end
b1, b2 = Blank.new, Blank.new
p [b1.eq(b1), b1.eq(b2), b1.ne(b1), b1.ne(b2), b1.bang]

p [send(:==, self), send(:==, 1), send(:!=, 1), send(:===, self), send(:<=>, self), send(:!)]

class ClsOps
  R_EQ = send(:==, ClsOps)
  R_NE = send(:!=, Integer)
  R_EQQ = send(:===, ClsOps.new)
  R_LE = send(:<=, Object)
  def self.eq(o) = send(:==, o)
  def self.ne(o) = send(:!=, o)
  def self.eqq(o) = send(:===, o)
  def self.lt(o) = send(:<, o)
end
class SubClsOps < ClsOps; end
p [ClsOps::R_EQ, ClsOps::R_NE, ClsOps::R_EQQ, ClsOps::R_LE]
p [ClsOps.eq(ClsOps), ClsOps.eq(SubClsOps), ClsOps.ne(SubClsOps), ClsOps.eqq(ClsOps.new), SubClsOps.lt(ClsOps)]

class MyArr < Array
  def get(i) = send(:[], i)
  def set(i, v) = send(:[]=, i, v)
  def add(o) = send(:+, o)
  def eq(o) = send(:==, o)
end
ma = MyArr.new([1, 2])
ma.set(0, 10)
p [ma.get(0), ma.add([3]), ma.eq([10, 2]), ma.eq([1, 2])]

class MyHash < Hash
  def get(k) = send(:[], k)
  def set(k, v) = send(:[]=, k, v)
  def eq(o) = send(:==, o)
end
mh = MyHash.new
mh.set(:a, 1)
p [mh.get(:a), mh.eq({ a: 1 }), mh.eq({ a: 2 })]

class Vec
  attr_reader :x
  def initialize(x) = @x = x
  def +(o) = Vec.new(x + o.x)
  def -(o) = Vec.new(x - o.x)
  def *(o) = Vec.new(x * o.x)
  def /(o) = Vec.new(x / o.x)
  def %(o) = Vec.new(x % o.x)
  def **(o) = Vec.new(x ** o.x)
  def &(o) = Vec.new(x & o.x)
  def |(o) = Vec.new(x | o.x)
  def ^(o) = Vec.new(x ^ o.x)
  def <<(o) = Vec.new(x << o.x)
  def >>(o) = Vec.new(x >> o.x)
  def =~(o) = x == o.x ? 0 : nil
  def !~(o) = x != o.x
  def [](i) = x + i
  def []=(i, v)
    @x = i + v
  end
  def -@ = -@x
  def +@ = +@x
  def ~ = ~@x
  def run_all(o)
    r = [send(:+, o).x, send(:-, o).x, send(:*, o).x, send(:/, o).x,
         send(:%, o).x, send(:**, o).x, send(:&, o).x, send(:|, o).x,
         send(:^, o).x, send(:<<, o).x, send(:>>, o).x,
         send(:=~, o), send(:!~, o), send(:[], 10),
         send(:-@), send(:+@), send(:~)]
    send(:[]=, 100, 5)
    r << @x
  end
end
p Vec.new(6).run_all(Vec.new(2))
