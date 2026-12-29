# spinel: gc-stress
# `a != b` asks the == that stands where it runs, and `a < b` the <=>.
class A; def ==(o) = true; end
a = A.new; b = A.new
x = [A.new, 1, "s"]
p a != b, a != x[1], a == x[1]
def late(q) = A.new != q
p late(x[1])
class A; def ==(o) = false; end
p a != b, a != x[1], a == x[1], late(x[1]), late(x[2])
class A; undef ==; end
begin; p a != b; rescue NoMethodError => e; puts e.message.sub(/0x\h+/, "X"); end

# none of its own first
class N; end
n = N.new
p n != N.new, n != n, n != 1
class N; def ==(o) = true; end
p n != N.new, n != n, n != 1

# on self, of a class below, and by name
class P
  attr_reader :x
  def initialize(x) = @x = x
  def ==(o) = o.is_a?(P) && x == o.x
  def go(o) = self != o
end
class Q < P; def ==(o) = !super; end
r = [P.new(1), P.new(2), Q.new(1), Q.new(2)]
r.each { |i| p r.map { |j| [i.go(j), i != j] } }
class P; def ==(o) = false; end
r.each { |i| p r.map { |j| [i.go(j), i != j] } }
p r[0]&.!=(r[1]), r[0].send(:!=, r[1]), r[0].public_send(:!=, r[1]), r.map { _1.!=(r[0]) }

# the answer of == is only tested
class T; def ==(o) = o.nil? ? nil : 5; end
def any(i) = [1, nil, "s"][i]
3.times { |i| p T.new != any(i) }

class V
  include Comparable
  attr_reader :n
  def initialize(n) = @n = n
  def <=>(o) = n <=> o.n
end
v = V.new(1); w = V.new(2)
p v < w, v >= w, v != w, v.between?(v, w), v.clamp(w, w).n
class V; def <=>(o) = o.n <=> n; end
p v < w, v >= w, v != w, v.between?(w, v), v.clamp(v, v).n

# The answer's kind may change with the definition, against any operand.
class Kind
  def initialize(v) = @v = v
  def ==(_o) = @v
end
def kinds(a, b, list) = p(list.map { |x| [a != x, b != x] }, a != 1, b != b)
KINDS = [Kind.new(true), Kind.new(false), [1, "x", nil]]
kinds(*KINDS)
class Kind
  def ==(_o) = (@v ? 0 : nil)
end
kinds(*KINDS)
class Kind
  def ==(_o) = nil
end
kinds(*KINDS)

# Direct binding to a Boolean == when a subclass later overrides == with a non-Boolean return
class DirectBoolEq
  def ==(_o) = false
end
class SubStrEq < DirectBoolEq
end
mixed_eq = [1, "x"]
maybe_eq = ARGV.length > 0 ? nil : DirectBoolEq.new
p DirectBoolEq.new != mixed_eq[ARGV.length], maybe_eq != mixed_eq[ARGV.length]
class SubStrEq
  def ==(_o) = "truthy"
end
p DirectBoolEq.new != mixed_eq[ARGV.length], SubStrEq.new != mixed_eq[ARGV.length]

# Same direct-binding case when the base == yields (runs through its proc form)
class YieldBoolEq
  def ==(_o)
    yield if block_given?
    false
  end
end
class SubYieldStrEq < YieldBoolEq
end
p YieldBoolEq.new != mixed_eq[ARGV.length]
class SubYieldStrEq
  def ==(_o) = "truthy"
end
p YieldBoolEq.new != mixed_eq[ARGV.length], SubYieldStrEq.new != mixed_eq[ARGV.length]

# Same-name virtual == on a nullable receiver when another subclass later adds a non-Boolean ==
class VirtBaseEq
  def ==(_o) = true
end
class VirtSubBool < VirtBaseEq
  def ==(_o) = false
end
class VirtSubLateStr < VirtBaseEq
end
maybe_virt = ARGV.length > 0 ? nil : (ARGV.length > 1 ? VirtSubBool.new : VirtBaseEq.new)
p maybe_virt == VirtBaseEq.new
class VirtSubLateStr
  def ==(_o) = "truthy"
end
p VirtSubLateStr.new == VirtBaseEq.new

# Yielding Integer-or-nil == called via super in != (direct proc form)
class YieldOintSuper
  def initialize(v) = @v = v
  def ==(_o)
    yield if block_given?
    @v ? 1 : nil
  end
  def !=(o) = super
end
p YieldOintSuper.new(true) != 1, YieldOintSuper.new(false) != 1

# Virtual super in != where base == returns Integer-or-nil and subclass == returns Integer
class VirtOintBase
  def initialize(v) = @v = v
  def ==(_o)
    yield if block_given?
    @v ? 1 : nil
  end
  def !=(o) = super
end
class VirtOintSub < VirtOintBase
  def ==(_o) = 2
end
vb_nil = ARGV.length > 0 ? VirtOintSub.new(false) : VirtOintBase.new(false)
vb_int = ARGV.length > 0 ? VirtOintSub.new(true) : VirtOintBase.new(true)
vs_int = ARGV.length > 0 ? VirtOintBase.new(false) : VirtOintSub.new(false)
p vb_nil != 1, vb_int != 1, vs_int != 1

# Virtual != (both ordinary and super) where one arm returns Integer and another returns nil
class NilVsIntBase
  def ==(_o) = 1
end
class NilVsIntSub < NilVsIntBase
  def ==(_o) = nil
end
nv_sub = ARGV.length > 0 ? NilVsIntBase.new : NilVsIntSub.new
nv_base = ARGV.length > 0 ? NilVsIntSub.new : NilVsIntBase.new
p nv_sub != 1, nv_base != 1

class NilVsIntSuperBase
  def ==(_o) = 1
  def !=(o) = super
end
class NilVsIntSuperSub < NilVsIntSuperBase
  def ==(_o) = nil
end
nvs_sub = ARGV.length > 0 ? NilVsIntSuperBase.new : NilVsIntSuperSub.new
nvs_base = ARGV.length > 0 ? NilVsIntSuperSub.new : NilVsIntSuperBase.new
p nvs_sub != 1, nvs_base != 1
