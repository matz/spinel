# Method-body `extend M` (and `self.extend M`) in class methods of a fixed
# program class take effect only when the enclosing method runs, via
# class-side link cells (#10866 step 7).

module M1
  def greet(who)
    "hello #{who}"
  end
  private def secret
    :shh
  end
end

class BasicExt
  def self.own_m
    :own
  end
  def self.arm
    extend M1
  end
end

module Counter
  def bump
    @n = (@n || 0) + 1
  end
end
class SelfExt
  def self.arm
    self.extend(Counter)
  end
end

module ExtB
  def tag
    "B"
  end
  def only_b
    :b
  end
end
module ExtA
  def tag
    "A>" + super
  end
end
class MultiArg
  def self.arm
    extend ExtA, ExtB
  end
end

class ParentC
  def self.greet
    "parent"
  end
end
module ChildExt
  def greet
    "ext:" + super
  end
end
class ChildC < ParentC
  def self.arm
    extend ChildExt
  end
end

module InnerBase
  def from_inner
    :inner
  end
end
module OuterMod
  include InnerBase
  def from_outer
    :outer
  end
end
module EmptyTag
end
class MarkerHost
  def self.arm_outer
    extend OuterMod
  end
  def self.arm_tag
    extend EmptyTag
  end
end

module Ns
  class Worker
    def self.arm
      extend M1
    end
  end
end

module SharedExt
  def ping
    :pong
  end
end
class TwoArms
  def self.arm1
    extend SharedExt
  end
  def self.arm2
    extend SharedExt
  end
end

module MCond
  def ping
    :pong
  end
end
class CondArm
  def self.maybe(flag)
    if flag
      extend MCond
    end
  end
end

module NeverM
  def ghost
    :boo
  end
end
class NeverHost
  def self.arm
    extend NeverM
  end
end

module MMExt
  def greet
    :from_mod
  end
end
class WithCMM
  def self.method_missing(m, *a)
    [:mm, m]
  end
  def self.arm
    extend MMExt
  end
end

module CapMod
  def compute(x)
    x * 10
  end
end
class CapHost
  def self.arm
    extend CapMod
  end
end

module CapMod2
  def compute(x)
    x * 20
  end
end
class CapHost2
  def self.arm
    extend CapMod2
  end
end

module NilBlkMod
  def hi
    :hi_nil_blk
  end
end
class NilBlkHost
  def self.arm
    extend(NilBlkMod, &nil)
    nil
  end
end

module ReopenExtMod
  def ping
    :reopen_pong
  end
end
class ReopenExtHost
  def self.arm
    extend ReopenExtMod
    nil
  end
end
class ReopenExtHost
  extend ReopenExtMod
end

module PartialA
  def fa
    :pa
  end
end
module PartialB
  def fb
    :pb
  end
end
class PartialHost
  def self.arm_both
    extend PartialA, PartialB
    nil
  end
  def self.arm_a
    extend PartialA
    nil
  end
end

module IndirTag
end
module IndirOuter
  include IndirTag
  def from_indir_outer
    :indir_outer
  end
end
class IndirHost
  def self.arm_outer
    extend IndirOuter
    nil
  end
  def self.arm_tag
    extend IndirTag
    nil
  end
end

module ManyMarker
end
class ManyArms
  def self.arm0; extend ManyMarker; nil; end
  def self.arm1; extend ManyMarker; nil; end
  def self.arm2; extend ManyMarker; nil; end
  def self.arm3; extend ManyMarker; nil; end
  def self.arm4; extend ManyMarker; nil; end
  def self.arm5; extend ManyMarker; nil; end
  def self.arm6; extend ManyMarker; nil; end
  def self.arm7; extend ManyMarker; nil; end
  def self.arm8; extend ManyMarker; nil; end
  def self.arm9; extend ManyMarker; nil; end
  def self.arm10; extend ManyMarker; nil; end
  def self.arm11; extend ManyMarker; nil; end
  def self.arm12; extend ManyMarker; nil; end
  def self.arm13; extend ManyMarker; nil; end
  def self.arm14; extend ManyMarker; nil; end
  def self.arm15; extend ManyMarker; nil; end
  def self.arm16; extend ManyMarker; nil; end
  def self.arm17; extend ManyMarker; nil; end
  def self.arm18; extend ManyMarker; nil; end
  def self.arm19; extend ManyMarker; nil; end
  def self.arm20; extend ManyMarker; nil; end
  def self.arm21; extend ManyMarker; nil; end
  def self.arm22; extend ManyMarker; nil; end
  def self.arm23; extend ManyMarker; nil; end
  def self.arm24; extend ManyMarker; nil; end
  def self.arm25; extend ManyMarker; nil; end
  def self.arm26; extend ManyMarker; nil; end
  def self.arm27; extend ManyMarker; nil; end
  def self.arm28; extend ManyMarker; nil; end
  def self.arm29; extend ManyMarker; nil; end
  def self.arm30; extend ManyMarker; nil; end
  def self.arm31; extend ManyMarker; nil; end
  def self.arm32; extend ManyMarker; nil; end
  def self.arm33; extend ManyMarker; nil; end
  def self.arm34; extend ManyMarker; nil; end
  def self.arm35; extend ManyMarker; nil; end
  def self.arm36; extend ManyMarker; nil; end
  def self.arm37; extend ManyMarker; nil; end
  def self.arm38; extend ManyMarker; nil; end
  def self.arm39; extend ManyMarker; nil; end
  def self.arm40; extend ManyMarker; nil; end
  def self.arm41; extend ManyMarker; nil; end
  def self.arm42; extend ManyMarker; nil; end
  def self.arm43; extend ManyMarker; nil; end
  def self.arm44; extend ManyMarker; nil; end
  def self.arm45; extend ManyMarker; nil; end
  def self.arm46; extend ManyMarker; nil; end
  def self.arm47; extend ManyMarker; nil; end
  def self.arm48; extend ManyMarker; nil; end
  def self.arm49; extend ManyMarker; nil; end
  def self.arm50; extend ManyMarker; nil; end
  def self.arm51; extend ManyMarker; nil; end
  def self.arm52; extend ManyMarker; nil; end
  def self.arm53; extend ManyMarker; nil; end
  def self.arm54; extend ManyMarker; nil; end
  def self.arm55; extend ManyMarker; nil; end
  def self.arm56; extend ManyMarker; nil; end
  def self.arm57; extend ManyMarker; nil; end
  def self.arm58; extend ManyMarker; nil; end
  def self.arm59; extend ManyMarker; nil; end
  def self.arm60; extend ManyMarker; nil; end
  def self.arm61; extend ManyMarker; nil; end
  def self.arm62; extend ManyMarker; nil; end
  def self.arm63; extend ManyMarker; nil; end
  def self.arm64; extend ManyMarker; nil; end
  def self.arm65; extend ManyMarker; nil; end
end

module E1; end; module E2; end; module E3; end; module E4; end
module E5; end; module E6; end; module E7; end; module E8; end
module E9; def e9 = :nine; end
module OuterE
  include E1, E2, E3, E4, E5, E6, E7, E8
end
class CapE
  def self.arm; extend OuterE; nil; end
end
class CapE
  extend E1, E2, E3, E4, E5, E6, E7, E8
  extend E9
end

module SgPrepMarker; end
class SgPrepHost
  singleton_class.prepend SgPrepMarker
  def self.arm; extend SgPrepMarker; nil; end
end

def check_case(x)
  case x
  when EmptyTag then :tag
  when InnerBase then :inner
  else :none
  end
end

def check_poly(arr)
  arr.map { |x| [x.is_a?(EmptyTag), EmptyTag === x, x.is_a?(InnerBase), check_case(x)] }
end

begin
  BasicExt.greet("world")
rescue NoMethodError => e
  p [:basic_before_err, e.name]
end
p [:basic_before_refl,
   BasicExt.respond_to?(:greet),
   BasicExt.respond_to?(:secret),
   BasicExt.respond_to?(:secret, true),
   BasicExt.singleton_methods(true).sort,
   BasicExt.singleton_methods(false).sort,
   BasicExt.is_a?(M1),
   M1 === BasicExt]
BasicExt.arm
p [:basic_after_call, BasicExt.greet("world")]
p [:basic_after_refl,
   BasicExt.respond_to?(:greet),
   BasicExt.respond_to?(:secret),
   BasicExt.respond_to?(:secret, true),
   BasicExt.singleton_methods(true).sort,
   BasicExt.singleton_methods(false).sort,
   BasicExt.is_a?(M1),
   M1 === BasicExt]

begin
  SelfExt.bump
rescue NoMethodError => e
  p [:self_before_err, e.name]
end
SelfExt.arm
p [:self_after, SelfExt.bump, SelfExt.bump]

begin
  MultiArg.tag
rescue NoMethodError => e
  p [:multi_before, e.name]
end
MultiArg.arm
p [:multi_after, MultiArg.tag, MultiArg.only_b, MultiArg.is_a?(ExtA), MultiArg.is_a?(ExtB)]

p [:parent_before, ChildC.greet, ChildC.respond_to?(:greet), ChildC.is_a?(ChildExt)]
ChildC.arm
p [:parent_after, ChildC.greet, ChildC.respond_to?(:greet), ChildC.is_a?(ChildExt)]

p [:marker_before, check_poly([MarkerHost, 1])]
MarkerHost.arm_outer
p [:marker_mid, MarkerHost.from_inner, MarkerHost.from_outer, check_poly([MarkerHost, 1])]
MarkerHost.arm_tag
p [:marker_after, check_poly([MarkerHost, 1])]

p [:nested_before, Ns::Worker.respond_to?(:greet), Ns::Worker.is_a?(M1)]
Ns::Worker.arm
p [:nested_after, Ns::Worker.greet("ns"), Ns::Worker.respond_to?(:greet), Ns::Worker.is_a?(M1)]

p [:two_before, TwoArms.respond_to?(:ping), TwoArms.is_a?(SharedExt)]
TwoArms.arm2
p [:two_after, TwoArms.ping, TwoArms.respond_to?(:ping), TwoArms.is_a?(SharedExt)]

p [:cond_0, CondArm.respond_to?(:ping), CondArm.is_a?(MCond)]
CondArm.maybe(false)
p [:cond_false, CondArm.respond_to?(:ping), CondArm.is_a?(MCond)]
CondArm.maybe(true)
p [:cond_true, CondArm.ping, CondArm.respond_to?(:ping), CondArm.is_a?(MCond)]

p [:never, NeverHost.respond_to?(:ghost), NeverHost.is_a?(NeverM), NeverM === NeverHost]

p [:cmm_before, WithCMM.greet]
WithCMM.arm
p [:cmm_after, WithCMM.greet]

begin
  CapHost.method(:compute)
rescue NameError => e
  p [:cap_before, e.class, e.message]
end
CapHost.arm
p [:cap_after, CapHost.method(:compute).call(4)]
begin
  CapHost2.method(:compute)
rescue NameError => e
  p [:cap2_before, e.class, e.message]
end
CapHost2.arm
p [:cap2_after, CapHost2.method(:compute).call(4)]

p [:nil_blk_before, NilBlkHost.respond_to?(:hi)]
NilBlkHost.arm
p [:nil_blk_after, NilBlkHost.hi, NilBlkHost.is_a?(NilBlkMod)]

p [:reopen_ext, ReopenExtHost.ping, ReopenExtHost.respond_to?(:ping), ReopenExtHost.is_a?(ReopenExtMod)]

p [:partial_init, PartialHost.respond_to?(:fa), PartialHost.respond_to?(:fb), PartialHost.is_a?(PartialA), PartialHost.is_a?(PartialB)]
PartialHost.arm_a
p [:partial_after_a, PartialHost.fa, PartialHost.respond_to?(:fb),
   (begin; PartialHost.fb; rescue NoMethodError => e; e.name; end),
   PartialHost.is_a?(PartialA), PartialHost.is_a?(PartialB)]
PartialHost.arm_both
p [:partial_after_both, PartialHost.fa, PartialHost.fb, PartialHost.is_a?(PartialA), PartialHost.is_a?(PartialB)]

p [:indir_init, IndirHost.is_a?(IndirTag), IndirHost.is_a?(IndirOuter), IndirTag === IndirHost]
IndirHost.arm_tag
p [:indir_after_tag, IndirHost.is_a?(IndirTag), IndirHost.is_a?(IndirOuter), IndirTag === IndirHost, IndirHost.respond_to?(:from_indir_outer)]
IndirHost.arm_outer
p [:indir_after_outer, IndirHost.is_a?(IndirTag), IndirHost.is_a?(IndirOuter), IndirHost.from_indir_outer]

p [:many_before, ManyArms.is_a?(ManyMarker), ManyMarker === ManyArms]
ManyArms.arm65
p [:many_after, ManyArms.is_a?(ManyMarker), ManyMarker === ManyArms]

p [:uncond_cap, CapE.e9, CapE.is_a?(E1), CapE.is_a?(E8), CapE.is_a?(E9)]
p [:sg_prep_before, SgPrepHost.is_a?(SgPrepMarker)]
SgPrepHost.arm
p [:sg_prep_after, SgPrepHost.is_a?(SgPrepMarker)]

class LateHost
  def self.arm_late
    extend LateExtMod
    :ok
  end
end
begin
  p [:late_unexpected, LateHost.arm_late]
rescue NameError => e
  p [:late_rescued, e.class]
end
module LateExtMod
  def ping
    :late_pong
  end
end
p [:late_after_decl, LateHost.respond_to?(:ping), LateHost.is_a?(LateExtMod)]
p [:late_arm, LateHost.arm_late]
p [:late_after_arm, LateHost.respond_to?(:ping), LateHost.ping, LateHost.is_a?(LateExtMod)]

class AfterInitHost
  def self.arm_after
    extend AfterInitMod
    :after_ok
  end
end
module AfterInitMod
  def pong
    :after_pong
  end
end
p [:after_init_before, AfterInitHost.respond_to?(:pong), AfterInitHost.is_a?(AfterInitMod)]
p [:after_init_arm, AfterInitHost.arm_after]
p [:after_init_after, AfterInitHost.pong, AfterInitHost.is_a?(AfterInitMod)]

module CondAncMarker; end
class CondAncParentTaken
  extend CondAncMarker if ARGV.length == 0
end
class CondAncChildTaken < CondAncParentTaken
  def self.arm; extend CondAncMarker; nil; end
end
class CondAncParentSkipped
  extend CondAncMarker if ARGV.length > 0
end
class CondAncChildSkipped < CondAncParentSkipped
  def self.arm; extend CondAncMarker; nil; end
end
p [:cond_anc_before, CondAncParentTaken.is_a?(CondAncMarker), CondAncChildTaken.is_a?(CondAncMarker),
   CondAncParentSkipped.is_a?(CondAncMarker), CondAncChildSkipped.is_a?(CondAncMarker)]
CondAncChildTaken.arm
CondAncChildSkipped.arm
p [:cond_anc_after, CondAncParentTaken.is_a?(CondAncMarker), CondAncChildTaken.is_a?(CondAncMarker),
   CondAncParentSkipped.is_a?(CondAncMarker), CondAncChildSkipped.is_a?(CondAncMarker)]

module PrepEmptyMarker; end
module PrepEmptyOuter
  prepend PrepEmptyMarker
end
class PrepEmptyBodyHost
  def self.arm
    self.extend(PrepEmptyOuter)
    nil
  end
end
class PrepEmptyStaticHost
  extend PrepEmptyOuter
end
p [:prep_empty_before, PrepEmptyBodyHost.is_a?(PrepEmptyMarker), PrepEmptyStaticHost.is_a?(PrepEmptyMarker)]
PrepEmptyBodyHost.arm
p [:prep_empty_after, PrepEmptyBodyHost.is_a?(PrepEmptyMarker), PrepEmptyStaticHost.is_a?(PrepEmptyMarker)]
