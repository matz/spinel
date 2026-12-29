# frozen_string_literal: true
# Adversarial soundness tests for lr_rta class-value escape tracking,
# callback-table narrowing, core-receiver narrowing, and operator writes.
# Every case reopens/redefines the target method AFTER the first call so
# any missed reachability produces a wrong answer against CRuby 4.0.

out = []

# 1. inherited hook on a class that never escaped as a value
class RtaBaseHook
  def self.inherited(sub)
    $rta_sub = sub
  end
end

class RtaSubHook < RtaBaseHook
  def self.late_sub = :sub_v1
end
out << $rta_sub.late_sub
class RtaSubHook
  def self.late_sub = :sub_v2
end
out << $rta_sub.late_sub

# 2. included(base) hook escaping base
module RtaIncMod
  def self.included(base)
    $rta_inc = base
  end
end

class RtaIncCls
  include RtaIncMod
  def self.late_inc = :inc_v1
end
out << $rta_inc.late_inc
class RtaIncCls
  def self.late_inc = :inc_v2
end
out << $rta_inc.late_inc

# 3. method_added hook firing on an unescaped class
class RtaMaCls
  def self.method_added(name)
    $rta_ma = self if name == :trigger
  end
  def trigger = :ok
  def self.late_ma = :ma_v1
end
out << $rta_ma.late_ma
class RtaMaCls
  def self.late_ma = :ma_v2
end
out << $rta_ma.late_ma

# 4. Bare call inside conditional in a class body (reopened afterward)
$rta_cond = true
class RtaBranchCls
  if $rta_cond
    def self.branch_tag = :b1
    $rta_branch = branch_tag
  end
end
class RtaBranchCls
  def self.branch_tag = :b2
end
out << [$rta_branch, RtaBranchCls.branch_tag]

# 5. Reopened Object instance method escaping self from a class receiver (explicit + bare)
class Object
  def rta_obj_stash
    $rta_stashed_cls = self
    nil
  end
end

class RtaAliasEsc
  def self.late_alias = :a1
end
RtaAliasEsc.rta_obj_stash
out << $rta_stashed_cls.late_alias
class RtaAliasEsc
  def self.late_alias = :a2
end
out << $rta_stashed_cls.late_alias

# B1: bare call inside class body (itself, tap, Object#rta_obj_stash)
class RtaBareItself
  $rta_bare_itself = itself
  def self.val = :bi1
end
out << $rta_bare_itself.val
class RtaBareItself
  def self.val = :bi2
end
out << $rta_bare_itself.val

class RtaBareTap
  tap { |c| $rta_bare_tap = c }
  def self.val = :bt1
end
out << $rta_bare_tap.val
class RtaBareTap
  def self.val = :bt2
end
out << $rta_bare_tap.val

class RtaBareStash
  rta_obj_stash
  def self.val = :bs1
end
out << $rta_stashed_cls.val
class RtaBareStash
  def self.val = :bs2
end
out << $rta_stashed_cls.val

# 6. Escape via instance.class and &:class
class RtaInstCls
  def self.late_cls = :c1
end
c_from_inst = RtaInstCls.new.class
out << c_from_inst.late_cls
class RtaInstCls
  def self.late_cls = :c2
end
out << c_from_inst.late_cls

class RtaSymCls
  def self.late_sym = :sym1
end
c_from_sym = [RtaSymCls.new].map(&:class).first
out << c_from_sym.late_sym
class RtaSymCls
  def self.late_sym = :sym2
end
out << c_from_sym.late_sym

# 7. Escape via tap, class_exec, public_class_method, send (B6)
class RtaTapCls
  def self.late_tap = :t1
end
RtaTapCls.tap { |k| $rta_tapped = k }
out << $rta_tapped.send(:late_tap)
class RtaTapCls
  def self.late_tap = :t2
end
out << $rta_tapped.send(:late_tap)

class RtaExecCls
  def self.late_exec = :ex1
end
RtaExecCls.class_exec { $rta_exec = self }
out << $rta_exec.late_exec
class RtaExecCls
  def self.late_exec = :ex2
end
out << $rta_exec.late_exec

class RtaPcmCls
  def self.late_pcm = :pc1
end
c_pcm = RtaPcmCls.public_class_method(:late_pcm)
out << c_pcm.late_pcm
class RtaPcmCls
  def self.late_pcm = :pc2
end
out << c_pcm.late_pcm

# B6: Module escape via Module#included_modules
module RtaOwnMod
  def rta_owned_m = :ok
  def self.tag = :om1
end
class RtaOwnHolder
  include RtaOwnMod
end
m_own = RtaOwnHolder.included_modules[0]
out << m_own.tag
module RtaOwnMod
  def self.tag = :om2
end
out << m_own.tag

# B6: NoMethodError#receiver escaping an unescaped class
class RtaErrRecvCls
  def self.tag = :er1
end
begin
  RtaErrRecvCls.rta_no_such_method_xyz
rescue NoMethodError => e
  $rta_err_recv = e.receiver
end
out << $rta_err_recv.tag
class RtaErrRecvCls
  def self.tag = :er2
end
out << $rta_err_recv.tag

# 8. Reopened core ancestor class method dispatched through a subclass
class StandardError
  def self.rta_err_tag = :e1
end
class RtaErrSub < StandardError; end
out << RtaErrSub.rta_err_tag
class StandardError
  def self.rta_err_tag = :e2
end
out << RtaErrSub.rta_err_tag

# 9. Struct.new and Class.new builder blocks with conditional (B8)
RtaBuilderStruct = Struct.new(:x) do
  if $rta_cond
    def self.tag = :bs_v1
    $rta_bstruct_seen = tag
  end
end
class RtaBuilderStruct
  def self.tag = :bs_v2
end
out << [RtaBuilderStruct.new(7).x, $rta_bstruct_seen, RtaBuilderStruct.tag]

RtaBuilderClass = Class.new do
  if $rta_cond
    def self.tag = :bc_v1
    $rta_bcls_seen = tag
  end
end
class RtaBuilderClass
  def self.tag = :bc_v2
end
out << [$rta_bcls_seen, RtaBuilderClass.tag]

# 10 + B2: Trigger unprobed core method (t->cb = 1) BEFORE **= and respond_to?
_ = Warning.categories

class RtaPowOp
  def **(n)
    $rta_pow_seen = RtaPowTarget.val
    n
  end
end

class RtaPowTarget
  def self.val = :p1
end

class RtaPowRunner
  def self.run
    @v = RtaPowOp.new
    @v **= 2
  end
  run
end

class RtaPowTarget
  def self.val = :p2
end
out << [$rta_pow_seen, RtaPowTarget.val]

# 11 + B2: respond_to? calling respond_to_missing? on a class receiver after t->cb = 1, reopened afterward
class RtaRtmCls
  def self.respond_to_missing?(m, _priv = false)
    m == :magic_probe
  end
end
out << RtaRtmCls.respond_to?(:magic_probe)
class RtaRtmCls
  def self.respond_to_missing?(_m, _priv = false)
    false
  end
end
out << RtaRtmCls.respond_to?(:magic_probe)

# B3: RQ_CLASS on callbacks and implied calls targeting escaped classes (when/===, sort/<=>)
class RtaWhenCls
  def self.===(x) = (x == :w1)
end
c_when = RtaWhenCls
w1 = case :w1; when c_when then :hit1; else :miss1; end
class RtaWhenCls
  def self.===(x) = (x == :w2)
end
w2 = case :w1; when c_when then :hit2; else :miss2; end
out << [w1, w2]

class RtaCmpCls
  def self.ord = 1
  def self.<=>(other) = ord <=> other.ord
end
class RtaCmpOther
  def self.ord = 2
  def self.<=>(other) = ord <=> other.ord
end
s1 = [RtaCmpOther, RtaCmpCls].sort.map(&:ord)
class RtaCmpCls
  def self.ord = 10
end
s2 = [RtaCmpOther, RtaCmpCls].sort.map(&:ord)
out << [s1, s2]

# B4: Range.new (<=>) and Enumerable#find (ifnone.call)
class RtaRngPt
  attr_reader :n
  def initialize(n) = @n = n
  def <=>(o)
    $rta_rng_seen = RtaRngTarget.val
    @n <=> o.n
  end
end
class RtaRngTarget
  def self.val = :rg1
end
r_pt = Range.new(RtaRngPt.new(1), RtaRngPt.new(2))
class RtaRngTarget
  def self.val = :rg2
end
out << [r_pt.begin.n, $rta_rng_seen, RtaRngTarget.val]

class RtaIfNone
  def call = RtaFindTarget.val
end
class RtaFindTarget
  def self.val = :fn1
end
f1 = [1, 2].find(RtaIfNone.new) { false }
class RtaFindTarget
  def self.val = :fn2
end
f2 = [1, 2].find(RtaIfNone.new) { false }
out << [f1, f2]

# B5: Inherited method_missing on Sub escaping Sub, bare method_missing inside if, ConstantOrWrite
class RtaMmBase
  def self.method_missing(_m, *_a)
    $rta_mm_sub = self
  end
end
class RtaMmSub < RtaMmBase
  def self.tag = :mm1
end
RtaMmSub.rta_magic_call
out << $rta_mm_sub.tag
class RtaMmSub
  def self.tag = :mm2
end
out << $rta_mm_sub.tag

class RtaMmIfSub
  def self.method_missing(_m, *_a)
    $rta_mm_if = tag
  end
  def self.tag = :mi1
  if $rta_cond
    rta_bare_missing_xyz
  end
end
class RtaMmIfSub
  def self.tag = :mi2
end
out << [$rta_mm_if, RtaMmIfSub.tag]

class RtaOrWriteCls
  def self.tag = :ow1
end
RTA_OR_CLS ||= RtaOrWriteCls
c_ow = RTA_OR_CLS
out << c_ow.tag
class RtaOrWriteCls
  def self.tag = :ow2
end
out << c_ow.tag

# B5: const_missing inherited on Sub escaping Sub
class RtaCmBase
  def self.const_missing(_n)
    $rta_cm_sub = self
    42
  end
end
class RtaCmSub < RtaCmBase
  def self.tag = :cm1
end
_cm_v = RtaCmSub::RTA_NO_SUCH_CONST
out << $rta_cm_sub.tag
class RtaCmSub
  def self.tag = :cm2
end
out << $rta_cm_sub.tag

# B7: include(M) inside an instance method with method_missing + undef is_a?
module RtaImMod
  def self.tag = :im1
end
class RtaImCaller
  def method_missing(_m, *a)
    $rta_im_mod = a[0]
  end
  def run
    include(RtaImMod)
  end
end
RtaImCaller.new.run
out << $rta_im_mod.tag
module RtaImMod
  def self.tag = :im2
end
out << $rta_im_mod.tag

class RtaUndefTarget
  def self.tag = :ut1
end
class RtaGhost
  undef is_a?
  def method_missing(_m, *a)
    $rta_ghost_cls = a[0]
    false
  end
end
RtaGhost.new.is_a?(RtaUndefTarget)
out << $rta_ghost_cls.tag
class RtaUndefTarget
  def self.tag = :ut2
end
out << $rta_ghost_cls.tag

# R2-B1: plain_new initialize taking a typed String argument calls to_str
class RtaStrLike
  def to_str = "s1"
end
class RtaStrBox
  def initialize(s)
    @s = "x" + s
  end
  def val = @s
end
out << RtaStrBox.new("a").val
out << RtaStrBox.new(RtaStrLike.new).val
class RtaStrLike
  def to_str = "s2"
end
out << RtaStrBox.new(RtaStrLike.new).val

puts out.inspect
