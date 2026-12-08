# Explicit-receiver `K.include(M)` / `K.prepend(M)` and `K.class_eval` /
# `K.module_eval` `{ include M / prepend M }` inside method bodies targeting
# a fixed program class take effect only when the method runs, guarded by link
# cells for dispatch, super, presence queries, and ancestry queries (#10866 step 7).

module Greet
  def hi(x) = x + 1
end

module Loud
  def speak = super.upcase
end

module Extra
  def val = [:extra, super]
end

module Tag
  def tag = :tagged
end

module ModA
  def pick = :a
end
module ModB
  def pick = :b
  def b_only = :bo
end

module PreA
  def tag_p = "A>" + super
end
module PreB
  def tag_p = "B>" + super
end

module Inner
  def deep = :deep
end
module Outer
  include Inner
  def outer = @v * 2
end

module Marker; end
module Shared
  def ping = :pong
end
module NeverM
  def ghost = :boo
end

# 1. Empty class + two empty reopenings via top-level def K.include(M)
class EmptyHost; end
class TwoEmpty; end
class TwoEmpty; end
def arm_empty
  EmptyHost.include(Greet)
  TwoEmpty.include(Greet)
end

# 2. Prepend over own method with super via top-level def
class Dog
  def speak = "woof"
end
def boost_dog
  Dog.prepend(Loud)
end

# 3. Instance method of another class calling Target.include / Target.prepend
class Parent
  def val = :parent
end
class Child < Parent
  def speak = "hi"
end
class Runner
  def arm_child
    Child.include(Extra)
    Child.prepend(Loud)
  end
end

# 4. Class method of another class calling Other.include(M, &nil)
class OtherHost; end
class Boot
  def self.arm
    OtherHost.include(Greet, &nil)
  end
end

# 5. Conditional branch inside a method
class CondBox; end
def maybe_tag(flag)
  CondBox.include(Tag) if flag
end

# 6. class_eval / module_eval / class_exec in method bodies
class EvalHost; end
class ModEvalHost
  def speak = "me"
end
class ExecHost; end
class SelfEvalHost; end
def arm_eval
  EvalHost.class_eval { include Greet }
end
def arm_mod_eval
  ModEvalHost.module_eval { prepend Loud }
end
def arm_exec(log)
  ExecHost.class_exec(:armed) do |t|
    log << t
    include Greet
  end
end
def arm_self_eval
  SelfEvalHost.class_eval do
    self.include Greet
  end
end

# 7. Multi-arg K.include and K.prepend
class MultiInc; end
class MultiPre
  def tag_p = "base"
end
def arm_multi
  MultiInc.include(ModA, ModB)
  MultiPre.prepend(PreA, PreB)
end

# 8. Namespaced class + nested module + ivar
module Ns
  class Worker
    def initialize(v) = @v = v
  end
  class WorkerCE
    def initialize(v) = @v = v
  end
end
def arm_ns
  Ns::Worker.include(Outer)
  Ns::WorkerCE.class_eval { include Outer }
end

# 9. Empty marker module + polymorphic is_a? / case when
class Marked; end
class MarkedCE; end
def arm_marked
  Marked.include(Marker)
  MarkedCE.class_eval { include Marker }
end

def check_poly(arr)
  arr.map do |x|
    tag = case x
          when Marker then :marked
          else :plain
          end
    [x.is_a?(Marker), Marker === x, tag]
  end
end

# 10. Two different methods targeting the same class + module
class TwoArms; end
def arm_two_1
  TwoArms.include(Shared)
end
def arm_two_2
  TwoArms.include(Shared)
end

# 11. Never-called method
class NeverHost; end
def arm_never
  NeverHost.include(NeverM)
end

# 12. Final constant alias
class AliasHost; end
HostAlias = AliasHost
def arm_alias
  HostAlias.include(Greet)
end

# 13. Inside an iterator block in a method
class BlkHost; end
def arm_in_blk
  1.times { BlkHost.include(Greet) }
end

# 14. Method-body include of a module that prepends another module
module PrepInner
  def who_p = [:inner, super]
end
module WithPrep
  prepend PrepInner
  def who_p = :outer
end
class PrepIncHost; end
def arm_prep_inc
  PrepIncHost.include(WithPrep)
end
def check_prep_poly(arr)
  arr.map do |x|
    tag = case x
          when PrepInner then :inner
          else :plain
          end
    [x.is_a?(PrepInner), PrepInner === x, tag]
  end
end

# 15. Rescue-boxed exception subclass observing conditional include
module ExcMarker; end
class CondErr < StandardError; end
def check_exc_poly(arr)
  arr.map do |x|
    tag = case x
          when ExcMarker then :marked
          when StandardError then :std
          else :other
          end
    [x.is_a?(ExcMarker), ExcMarker === x, x.is_a?(StandardError), x.is_a?(ArgumentError), tag]
  end
end

# ---- Run checks ----

# 1
eh = EmptyHost.new
te = TwoEmpty.new
p [:empty_before, eh.respond_to?(:hi), EmptyHost.method_defined?(:hi), EmptyHost.include?(Greet), eh.is_a?(Greet), Greet === eh, EmptyHost.ancestors.take(2), te.respond_to?(:hi)]
begin
  eh.hi(1)
rescue NoMethodError => e
  p [:empty_err, e.name]
end
arm_empty
p [:empty_after, eh.respond_to?(:hi), EmptyHost.method_defined?(:hi), EmptyHost.include?(Greet), eh.is_a?(Greet), Greet === eh, EmptyHost.ancestors.take(2), eh.hi(1), te.hi(2)]
arm_empty
p [:empty_idem, eh.hi(3), EmptyHost.ancestors.take(2)]

# 2
d = Dog.new
p [:dog_before, d.speak, Dog.include?(Loud), d.is_a?(Loud), Dog.ancestors.take(2)]
boost_dog
p [:dog_after, d.speak, Dog.include?(Loud), d.is_a?(Loud), Dog.ancestors.take(2)]

# 3
ch = Child.new
p [:child_before, ch.val, ch.speak, Child.include?(Extra), Child.include?(Loud)]
Runner.new.arm_child
p [:child_after, ch.val, ch.speak, Child.include?(Extra), Child.include?(Loud)]

# 4
oh = OtherHost.new
p [:other_before, oh.respond_to?(:hi), OtherHost.include?(Greet)]
Boot.arm
p [:other_after, oh.respond_to?(:hi), OtherHost.include?(Greet), oh.hi(9)]

# 5
cb = CondBox.new
maybe_tag(false)
p [:cond_false, cb.respond_to?(:tag), CondBox.include?(Tag)]
maybe_tag(true)
p [:cond_true, cb.respond_to?(:tag), CondBox.include?(Tag), cb.tag]

# 6
ev = EvalHost.new
me = ModEvalHost.new
ex = ExecHost.new
se = SelfEvalHost.new
log = []
p [:eval_before, ev.respond_to?(:hi), me.speak, ex.respond_to?(:hi), se.respond_to?(:hi)]
arm_eval
arm_mod_eval
arm_exec(log)
arm_self_eval
p [:eval_after, ev.hi(4), EvalHost.include?(Greet), me.speak, ModEvalHost.include?(Loud), log, ex.hi(5), se.hi(6)]

# 7
mi = MultiInc.new
mp = MultiPre.new
p [:multi_before, mi.respond_to?(:pick), mp.tag_p]
arm_multi
p [:multi_after, mi.pick, mi.b_only, MultiInc.ancestors.take(3), mp.tag_p, MultiPre.ancestors.take(3)]

# 8
w1 = Ns::Worker.new(21)
w2 = Ns::WorkerCE.new(10)
p [:ns_before, w1.respond_to?(:deep), w1.respond_to?(:outer), Ns::Worker.include?(Inner), w2.respond_to?(:outer)]
arm_ns
p [:ns_after, w1.deep, w1.outer, Ns::Worker.include?(Inner), w1.is_a?(Inner), w2.deep, w2.outer, w2.is_a?(Inner)]

# 9
mk = Marked.new
mkc = MarkedCE.new
p [:mark_before, Marked.include?(Marker), MarkedCE.include?(Marker), check_poly([mk, mkc, 1])]
arm_marked
p [:mark_after, Marked.include?(Marker), MarkedCE.include?(Marker), Marked.ancestors.take(2), check_poly([mk, mkc, 1])]

# 10
ta = TwoArms.new
p [:two_before, ta.respond_to?(:ping), TwoArms.include?(Shared)]
arm_two_2
p [:two_after, ta.ping, ta.respond_to?(:ping), TwoArms.include?(Shared)]

# 11
nh = NeverHost.new
p [:never, nh.respond_to?(:ghost), NeverHost.include?(NeverM), nh.is_a?(NeverM)]

# 12
ah = AliasHost.new
p [:alias_before, ah.respond_to?(:hi), AliasHost.include?(Greet)]
arm_alias
p [:alias_after, ah.hi(41), AliasHost.include?(Greet)]

# 13
bh = BlkHost.new
p [:blk_before, bh.respond_to?(:hi), BlkHost.include?(Greet)]
arm_in_blk
p [:blk_after, bh.hi(99), BlkHost.include?(Greet)]

# 14
ph = PrepIncHost.new
p [:prep_inc_before, ph.is_a?(PrepInner), PrepInner === ph, PrepIncHost.include?(PrepInner), PrepIncHost.ancestors.take(3), check_prep_poly([ph, 1])]
arm_prep_inc
p [:prep_inc_after, ph.who_p, ph.is_a?(PrepInner), PrepInner === ph, PrepIncHost.include?(PrepInner), PrepIncHost.ancestors.take(3), check_prep_poly([ph, 1])]

# 15
exc_box = nil
begin
  raise CondErr, "boom"
rescue => ex
  exc_box = ex
end
p [:exc_before, exc_box.is_a?(ExcMarker), ExcMarker === exc_box, exc_box.is_a?(StandardError), check_exc_poly([exc_box, 1])]
class CondErr
  include ExcMarker if ARGV.length == 0
end
p [:exc_after, exc_box.is_a?(ExcMarker), ExcMarker === exc_box, exc_box.is_a?(StandardError), check_exc_poly([exc_box, 1])]

# 16: Deep (>17) prepend chain brought in by method-body include
module DP18; end
module DP17; prepend DP18; end
module DP16; prepend DP17; end
module DP15; prepend DP16; end
module DP14; prepend DP15; end
module DP13; prepend DP14; end
module DP12; prepend DP13; end
module DP11; prepend DP12; end
module DP10; prepend DP11; end
module DP9; prepend DP10; end
module DP8; prepend DP9; end
module DP7; prepend DP8; end
module DP6; prepend DP7; end
module DP5; prepend DP6; end
module DP4; prepend DP5; end
module DP3; prepend DP4; end
module DP2; prepend DP3; end
module DP1; prepend DP2; end
module DP0; prepend DP1; end
class DPHost; end
def arm_dp
  DPHost.include(DP0)
  nil
end
def check_dp_poly(arr)
  arr.map { |x| x.is_a?(DP18) }
end
dp = DPHost.new
p [:dp_before, DPHost.ancestors.include?(DP18), DPHost.include?(DP18), dp.is_a?(DP18), check_dp_poly([dp, 1])]
arm_dp
p [:dp_after, DPHost.ancestors.include?(DP18), DPHost.include?(DP18), dp.is_a?(DP18), check_dp_poly([dp, 1])]

# 17: Nested ExcNs::ShadowExc declared before top-level ShadowExc
module ExcTag; end
module ExcNs
  class ShadowExc < StandardError; end
end
class ShadowExc < StandardError; end
class ExcNs::ShadowExc
  include ExcTag if ARGV.length == 0
end
def check_exc_tag(arr)
  arr.map { |x| x.is_a?(ExcTag) }
end
e_nested = nil
begin; raise ExcNs::ShadowExc, "n"; rescue => e; e_nested = e; end
e_top = nil
begin; raise ShadowExc, "t"; rescue => e; e_top = e; end
p [:shadow_exc, check_exc_tag([e_nested, e_top, 1])]

# 18: Module P with false conditional include + true conditional prepend of T
module DualT; end
module DualP
  include DualT if ARGV.length == 1
  prepend DualT if ARGV.length == 0
end
module DualM
  prepend DualP
end
class DualK; end
def arm_dual
  DualK.include(DualM)
  nil
end
p [:dual_before, DualK.ancestors.include?(DualT)]
arm_dual
p [:dual_after, DualK.ancestors.include?(DualT)]

# 19: Direct K.include(D) where D has false conditional include + true conditional prepend of T
module DualDirT; end
module DualDirD
  include DualDirT if ARGV.length == 1
  prepend DualDirT if ARGV.length == 0
end
class DualDirK; end
def arm_dual_dir
  DualDirK.include(DualDirD)
  nil
end
p [:dual_dir_before, DualDirK.ancestors.include?(DualDirT)]
arm_dual_dir
p [:dual_dir_after, DualDirK.ancestors.include?(DualDirT)]

# 20: Earlier class-body include strictly ahead of def arm + non-overlapping module prepend
module PriorMod; def prior_v; :prior; end; end
module NonOvlpPre; def pre_v; :pre; end; end
module LaterMod; prepend NonOvlpPre; def later_v; :later; end; end
class OrderHost
  include PriorMod
end
def arm_order
  OrderHost.include(LaterMod)
  nil
end
p [:order_before, OrderHost.ancestors.take(2)]
arm_order
p [:order_after, OrderHost.ancestors.take(4), OrderHost.new.prior_v, OrderHost.new.pre_v, OrderHost.new.later_v]
