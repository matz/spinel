# Conditional class bodies in value expressions (`&&`, `||`, `?:`, `||=`, `&.`)
# and body-version / conditional / value-body `initialize` definitions.

f0 = ARGV.size == 999
f1 = ARGV.size == 0

# 1. Conditional value class bodies: false and true branches without a lambda
class A; def m = 0; end
z = f0 && (class A; def m = 1; end; 0)
p [:a1, A.new.m]
z = f1 && (class A; def m = 2; end; 0)
p [:a2, A.new.m]
z = f0 ? (class A; def m = 3; end; 0) : (class A; def m = 4; end; 0)
p [:a3, A.new.m]
z = f1 || (class A; def m = 5; end; 0)
p [:a4, A.new.m]
z = f0 || (class A; def m = 6; end; 0)
p [:a5, A.new.m]
ov = nil
ov ||= (class A; def m = 7; end; 1)
p [:a6, A.new.m]
ov ||= (class A; def m = 8; end; 2)
p [:a7, A.new.m]

# 2. Conditional value class bodies combined with a lambda def
class B; def m = 0; end
z = f1 && (class B; def m = 1; end; 0)
p [:b1, B.new.m]
z = f1 ? (class B; def m = 3; end; 0) : 0
p [:b2, B.new.m]
lb = -> { class B; def m = 6; end }
p [:b3, B.new.m]
lb.call
p [:b4, B.new.m]

# 3. Conditional value class body extend (false and true)
module ME; def hi = :hi; end
class CE1; end
class CE2; end
z = f0 && (class CE1; extend ME; end; 0)
p [:ce1, (CE1.hi rescue $!.class)]
z = f1 && (class CE2; extend ME; end; 0)
p [:ce2, CE2.hi]

# 4. Conditional value class body include (false and true)
module MI; def lo = :lo; end
class CI1; end
class CI2; end
z = f0 && (class CI1; include MI; end; 0)
p [:ci1, CI1.new.respond_to?(:lo), (CI1.new.lo rescue $!.class)]
z = f1 && (class CI2; include MI; end; 0)
p [:ci2, CI2.new.respond_to?(:lo), CI2.new.lo]

# 5. Conditional value class body visibility & undef
class CV
  def pub = :pub
  def gone = :gone
end
z = f0 && (class CV; private :pub; undef_method :gone; end; 0)
p [:cv0, CV.new.pub, CV.new.gone]
z = f1 && (class CV; private :pub; undef_method :gone; end; 0)
p [:cv1, (CV.new.pub rescue $!.class), CV.new.send(:pub), (CV.new.gone rescue $!.class)]

# 6. Body-version initialize (multi-version: placed + lambda)
class I1
  attr_reader :v
  def initialize = @v = 1
end
l1 = -> { class I1; def initialize = @v = 2; end }
p [:i1_before, I1.new.v]
l1.call
p [:i1_after, I1.new.v]

# 7. Body-version initialize (single-version in lambda, 1 arg vs BasicObject 0 args)
class I2
  attr_reader :v
end
l2 = -> { class I2; def initialize(x) = @v = x; end }
p [:i2_before, I2.new.v]
l2.call
p [:i2_after, I2.new(42).v]

# 8. Body-version initialize called from another lambda spanning l.call
class I3
  attr_reader :v
end
make3 = -> { I3.new }
l3 = -> { class I3; def initialize = @v = 99; end }
p [:i3_before, make3.call.v]
l3.call
p [:i3_after, make3.call.v]

# 9. Single-version conditional initialize (`if` and `&&`)
class I4
  attr_reader :v
end
if f0
  class I4; def initialize(x) = @v = x; end
end
p [:i4_false, I4.new.v]

class I5
  attr_reader :v
end
z = f0 && (class I5; def initialize(x) = @v = x; end; 0)
p [:i5_false, I5.new.v]
z = f1 && (class I5; def initialize(x) = @v = x; end; 0)
p [:i5_true, I5.new(77).v]

# 10. Body-version initialize with super in subclass & Exception subclass
class BaseI
  attr_reader :x
  def initialize(x) = @x = x
end
class SubI < BaseI; end
lsub = -> { class SubI; def initialize(x) = super(x * 10); end }
p [:sub_before, SubI.new(3).x]
lsub.call
p [:sub_after, SubI.new(3).x]

class ExcI < StandardError; end
lexc = -> { class ExcI; def initialize(m) = super("[#{m}]"); end }
p [:exc_before, ExcI.new("a").message]
lexc.call
p [:exc_after, ExcI.new("a").message]

# 11. Value-body initialize (placed, not held)
class V1
  attr_reader :v
  def v_tag = :before
end
p [:v1_before, V1.new.v, V1.new.v_tag]
z = [(class V1; def initialize = @v = :val; def v_tag = :after; end; 0)]
p [:v1_after, V1.new.v, V1.new.v_tag]

# 12. Inherited versioned initialize with default parameter reading self.class
class DefBase
  attr_reader :k
  def initialize(k = self.class) = @k = k
end
class DefSub < DefBase; end
ldef = -> { class DefBase; def initialize(k = self.class) = @k = k; end }
p [:def_sub, DefSub.new.k.name]
ldef.call
p [:def_sub2, DefSub.new.k.name]

# 13. Conditional class constant header (`&&` and `&.`) must not dominate `defined?`
class SafeSink; def take(v) = v; end
nil_sink = f0 ? SafeSink.new : nil
live_sink = f1 ? SafeSink.new : nil
z = f0 && (class CondConst1; end; 0)
p [:cc1, defined?(CondConst1)]
z = nil_sink&.take((class CondConst2; end; 0))
p [:cc2, defined?(CondConst2)]
z = live_sink&.take((class CondConst3; def tag = :cc3; end; 0))
p [:cc3, defined?(CondConst3), CondConst3.new.tag]

# 14. Conditional alias_method inside a value class body must not dominate later calls
class AlCls
  def a = :a
  def b = :b
end
z = f0 && (class AlCls; alias_method :b, :a; end; 0)
p [:al0, AlCls.new.b]

# 15. Conditional extend followed by an unconditional extend
module ME2; def hi = :hi2; end
class CE3; end
z = f0 && (class CE3; extend ME2; end; 0)
class CE3; extend ME2; end
p [:ce3, CE3.hi]

# 16. Blockless `new` on a yielding versioned initialize
class YInit
  attr_reader :v
  def initialize(x) = (@v = block_given? ? yield(x) : x)
end
ly = -> { class YInit; def initialize(x) = (@v = block_given? ? yield(x * 10) : x * 10); end }
make_y = -> { YInit.new(2).v }
p [:yi_before, make_y.call]
ly.call
p [:yi_after, make_y.call]

