# a method of a Data class that writes an instance variable raises FrozenError: the object is frozen
A = Data.define(:q) do
  def w = (@z = 2)
  def o = (@z ||= 3)
  def a = (@z += 1)
  def m = (@y, @z = 1, 2)
  def s = instance_variable_set(:@z, 5)
  def q! = (@q = 9)
end
x = A.new(q: 1)
%i[w o a m s q!].each do |n|
  case n
  when :w then x.w
  when :o then x.o
  when :a then x.a
  when :m then x.m
  when :s then x.s
  else x.q!
  end
  puts "#{n} wrote"
rescue => e
  puts "#{n}: #{e.class}: #{e.message}"
end
p x, x.q

# in a class of its own under Data.define
class B < Data.define(:q)
  def w = (@z = 2)
end
begin
  B.new(q: 1).w
rescue => e
  p e.class, e.message
end

# initialize writes ahead of super, while the object is not frozen
C = Data.define(:q) do
  def initialize(q:)
    @k = q
    super(q: q)
  end
  def k = @k
end
p C.new(q: 4).k

# an initialize with no super leaves the object unfrozen
D = Data.define(:q) do
  def initialize(q:)
    @k = q
  end
  def set(v) = (@k = v)
end
p D.new(q: 4).set(1)
class E < D
  def also(v) = (@j = v)
end
p E.new(q: 4).also(2)

def t
  p yield
rescue => e
  p e.class
end
# the object is frozen where a super reaches Data#initialize, at run time
B1 = Data.define(:q) do; def set(v) = (@k = v); end
class A1 < B1; def initialize(q:); @k = q; end; end
t { A1.new(q: 4).set(1) }
B2 = Data.define(:q) do; def initialize(q:); @k = q; end; def set(v) = (@k = v); end
class A2 < B2; def initialize(q:) = super; end
t { A2.new(q: 4).set(1) }
module Inc; def initialize(q:) = super; end
class A3 < B2; include Inc; end
t { A3.new(q: 4).set(1) }
module Pre; def initialize(q:) = super; end
class A4 < B2; prepend Pre; end
t { A4.new(q: 4).set(1) }
C1 = Data.define(:q) do; def initialize(q:); super if q == 5; end; def set(v) = (@k = v); end
t { C1.new(q: 4).set(1) }
t { C1.new(q: 5).set(1) }
C2 = Data.define(:q) do; def initialize(q:); if q == 5 then super else 0 end; end; def set(v) = (@k = v); end
t { C2.new(q: 4).set(1) }
C3 = Data.define(:q) do; def initialize(q:); q == 5 ? super : 0; end; def set(v) = (@k = v); end
t { C3.new(q: 4).set(1) }
C4 = Data.define(:q) do; def initialize(q:); case q when 5 then super end; end; def set(v) = (@k = v); end
t { C4.new(q: 4).set(1) }
C5 = Data.define(:q) do; def initialize(q:); return if q == 4; super; end; def set(v) = (@k = v); end
t { C5.new(q: 4).set(1) }
t { C5.new(q: 5).set(1) }
C6 = Data.define(:q) do; def initialize(q:); 0.times { super(q: q) }; end; def set(v) = (@k = v); end
t { C6.new(q: 4).set(1) }
C7 = Data.define(:q) do; def initialize(q:); -> { super(q: q) }; end; def set(v) = (@k = v); end
t { C7.new(q: 4).set(1) }
C8 = Data.define(:q) do; def initialize(q:); begin; raise "x" if q == 4; super; rescue; end; end; def set(v) = (@k = v); end
t { C8.new(q: 4).set(1) }
C9 = Data.define(:q) do; def initialize(q:); super(q: q * 2); @k = 1; end; def set(v) = (@k = v); end
t { C9.new(q: 4) }
D1 = Data.define(:q) do; def initialize(q:) = super; def set(v) = (@k = v); end
t { D1.new(q: 4).set(1) }
t { D1.new(q: 4).dup.set(1) }
t { D1.new(q: 4).with(q: 2).set(1) }
t { [C1.new(q: 4).frozen?, D1.new(q: 4).frozen?] }
# a `super` whose keywords are splatted freezes the object too, and a Struct's does not
K1 = Data.define(:q) do; def initialize(**kw) = super(**kw); def set(v) = (@k = v); end
t { [K1.new(q: 1).frozen?, K1.new(q: 1).q] }
t { K1.new(q: 1).set(2) }
K2 = Data.define(:q) do; def initialize(**kw); super(**kw); @after = 1; end; end
t { K2.new(q: 1) }
K3 = Data.define(:q, :r) do; def initialize(*a, **kw) = super(*a, **kw); def set(v) = (@k = v); end
t { [K3.new(q: 1, r: 2).frozen?, K3.new(1, 2).r] }
t { K3.new(q: 1, r: 2).set(3) }
K4 = Data.define(:q) do; def initialize(...) = super(...); def set(v) = (@k = v); end
t { [K4.new(q: 1).frozen?, K4.new(1).q] }
t { K4.new(q: 1).set(2) }
K5 = Data.define(:q) do; def initialize(q:) = super(**{q: q}); def set(v) = (@k = v); end
t { K5.new(q: 1).set(2) }
class K6 < K1; end
class K7 < K6; def initialize(**kw); super; @j = 1; end; end
t { [K6.new(q: 1).frozen?, K6.new(q: 1).q] }
t { K6.new(q: 1).set(2) }
t { K7.new(q: 1) }
t { x = [K1, 1][ARGV.size]; x.new(q: 1).set(1) }
S1 = Struct.new(:q) do; def initialize(**kw) = super(**kw); def set(v) = (@k = v); end
t { s = S1.new(q: 1); s.q = 2; [s.frozen?, s.q, s.set(3)] }

# `with` freezes where `new` does: an initialize which reaches no Data#initialize leaves the object open
class Open0 < Data.define(:a, :b)
  def initialize(a:, b: 2) = @z = 1
  def set = @z = 5
end
class Open < Open0
  def initialize(a:, b: 2) = super(a: a, b: b)
end
def look
  p yield
rescue FrozenError => e
  p e.class
end
look { Open.new(a: 1).with(a: 8).set }
look { Open.new(a: 1).with(a: 8).frozen? }
look { Open.new(a: 1).with(**{ a: 3 }).set }
boxed = [Open.new(a: 1), 1][ARGV.size]
look { boxed.with(a: 8).set }
Some = Data.define(:a) do
  def initialize(a:) = (super if a == 7)
  def set = @z = 5
end
look { Some.new(a: 7).with(a: 1).set }
look { Some.new(a: 1).with(a: 7).set }
