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
