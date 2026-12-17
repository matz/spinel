# Repeated extend and prepend deduplication, singleton_class.ancestors,
# singleton_class.prepend, and super across the singleton ancestor chain.

module A
  def inherited(b)
    puts "A"
    super
  end
end

module B
  def inherited(b)
    puts "B"
    super
  end
end

class C
  extend A
  extend B
  extend A
end

class S < C; end
p C.singleton_class.ancestors.take(5)
p S.singleton_class.ancestors.take(6)

# repeated extend across a superclass chain
class Base
  extend A
end

class Mid < Base
  extend B
  extend A
end

class Sub < Mid; end
p Mid.singleton_class.ancestors.take(5)
p Sub.singleton_class.ancestors.take(6)

# repeated prepend on a class and include/prepend interaction
module PA
  def f = ["PA", *super]
end

module PB
  def f = ["PB", *super]
end

class PBase
  def f = ["PBase"]
end

class P1 < PBase
  prepend PA
  prepend PB
  prepend PA
end
p P1.new.f
p P1.ancestors.take(4)

class P2
  include PA
  prepend PA
end

class P3
  prepend PA
  include PA
end

class P4Base
  include PA
end

class P4Sub < P4Base
  prepend PA
end
p P2.ancestors.take(4)
p P3.ancestors.take(4)
p P4Sub.ancestors.take(5)

# singleton_class.prepend, extend, class << self, and super order
module SP
  def call_chain = ["SP", *super]
end

module SE
  def call_chain = ["SE"]
end

class Full
  extend SE
  singleton_class.prepend SP
  singleton_class.prepend SP

  def self.call_chain = ["Full", *super]
end
p Full.call_chain
p Full.singleton_class.ancestors.take(5)
p Full.respond_to?(:call_chain), Full.singleton_class.method_defined?(:call_chain)
p Full.singleton_class.include?(SE), Full.singleton_class.include?(SP)
p Full.singleton_class < SE, Full.singleton_class < SP
p Full.is_a?(SE), Full.is_a?(SP)

# hooks for extend, singleton_class.include, and singleton_class.prepend
$hook_log = []

module H1
  def self.included(base) = ($hook_log << [:inc1, base])
  def self.prepended(base) = ($hook_log << [:prep1, base])
  def self.extended(base) = ($hook_log << [:ext1, base])
end

module H2
  def self.included(base) = ($hook_log << [:inc2, base])
end

class Hooked
  extend H1
  extend H1
  class << self
    include H2
    prepend H1
  end
end
p $hook_log
p Hooked.singleton_class.ancestors.take(5)

# multi-argument extend and module extend self
module ME1
  def g = ["ME1", *super]
end

module ME2
  def g = ["ME2"]
end

class MultiExt
  extend ME1, ME2
end
p MultiExt.g
p MultiExt.singleton_class.ancestors.take(4)

module SelfExt
  extend self
  extend self
  def hi = :hi
end
p SelfExt.hi
p SelfExt.singleton_class.ancestors.take(3)

# methods, singleton_methods, and singleton_class.instance_methods(false)
module MM
  def from_m = 1
end

module MP
  def from_p = 2
end

class MBase
  def self.from_base = 3
end

class MChild < MBase
  def self.from_child = 4
  extend MM
  singleton_class.prepend MP
end
p MChild.methods(false).sort
p MChild.singleton_methods(false).sort
p MChild.singleton_methods(true).sort
p MChild.singleton_class.instance_methods(false).sort

# builtin singleton class ancestors
p Object.singleton_class.ancestors
p BasicObject.singleton_class.ancestors
p Class.singleton_class.ancestors
p Module.singleton_class.ancestors

# regular object singleton_class.prepend deduplication
module OA
  def run = ["OA", *super]
end

module OB
  def run = ["OB", *super]
end

class ObjBase
  def run = ["ObjBase"]
end

o = ObjBase.new
o.singleton_class.prepend OA
o.singleton_class.prepend OB
o.singleton_class.prepend OA
p o.run

# nested shared prepends and diamond prepend DAG deduplication
module PX; end
module PNA; prepend PX; end
module PNB; prepend PX; end
class PNC; prepend PNA; prepend PNB; end
class PNI; include PNA; include PNB; end
class PNIP; include PX; prepend PNA; end
p PNC.ancestors.take(5)
p PNI.ancestors.take(5)
p PNIP.ancestors.take(5)

dag_layers = [Module.new]
20.times do
  prev = dag_layers.last
  m1 = Module.new { prepend prev }
  m2 = Module.new { prepend prev }
  top = Module.new { prepend m1; prepend m2 }
  dag_layers << top
end
p dag_layers.last.ancestors.uniq.length

# super across a module both included and prepended
module BothM
  def f
    [:m, defined?(super), *(defined?(super) ? super : [])]
  end
  alias f_alias f
end
class BothBase
  def f = [:base]
end
class BothSub < BothBase
  include BothM
  prepend BothM
  def f = [:sub, *super]
end
class BothNoBase
  include BothM
  prepend BothM
  def f = [:nobase, *super]
end
p BothSub.new.f
p BothSub.new.send(:f)
p BothSub.new.method(:f).call
p BothSub.new.f_alias
p BothNoBase.new.f

module BothSM
  def sf = [:sm, *(defined?(super) ? super : [])]
end
class BothSBase
  def self.sf = [:sbase]
end
class BothSSub < BothSBase
  extend BothSM
  singleton_class.prepend BothSM
  def self.sf = [:ssub, *super]
end
p BothSSub.sf

module BothDM
  define_method(:g) { [:dm, *super()] }
end
class BothDBase
  def g = [:dbase]
end
class BothDSub < BothDBase
  include BothDM
  prepend BothDM
  def g = [:dsub, *super]
end
p BothDSub.new.g

module BothBlkM
  def h = [1].map { [:bm, *super] }.first
end
class BothBlkBase
  def h = [:bbase]
end
class BothBlkSub < BothBlkBase
  include BothBlkM
  prepend BothBlkM
  def h = [:bsub, *super]
end
p BothBlkSub.new.h

# earlier visibility and undef entries hide later definitions in listings
module VisP
  private
  def vf = :p
  protected
  def vg = :pg
end
class VisC
  def self.vf = :c
  def self.vg = :cg
  singleton_class.prepend VisP
end
vsc = VisC.singleton_class
p [VisC.public_methods.include?(:vf), VisC.public_methods.include?(:vg)]
p [VisC.protected_methods.include?(:vf), VisC.protected_methods.include?(:vg)]
p [VisC.private_methods.include?(:vf), VisC.private_methods.include?(:vg)]
p [VisC.methods.include?(:vf), VisC.methods.include?(:vg)]
p [VisC.public_methods(false).include?(:vf), VisC.private_methods(false).include?(:vf)]
p [vsc.public_instance_methods.include?(:vf), vsc.public_instance_methods.include?(:vg)]
p [vsc.protected_instance_methods.include?(:vf), vsc.protected_instance_methods.include?(:vg)]
p [vsc.private_instance_methods.include?(:vf), vsc.private_instance_methods.include?(:vg)]
p [vsc.instance_methods.include?(:vf), vsc.instance_methods.include?(:vg)]
p [vsc.public_instance_methods(false).include?(:vf), VisC.singleton_methods.include?(:vf)]

class VisInst
  def vf = :i
  prepend VisP
end
p [VisInst.public_instance_methods.include?(:vf), VisInst.private_instance_methods.include?(:vf), VisInst.instance_methods.include?(:vf)]

class UndefBase
  def self.ub = 1
  def ui = 2
end
class UndefSub < UndefBase
  class << self
    undef_method :ub
  end
  undef_method :ui
end
p [UndefSub.public_methods.include?(:ub), UndefSub.instance_methods.include?(:ui)]

# unrelated inherited extend preserves Method#owner for Kernel private methods
module EmptyExt; end
module PutsExt
  def puts = :custom
end
class OwnerBase; end
class OwnerSub < OwnerBase; end
m_puts = OwnerSub.method(:puts)
p [m_puts.owner, OwnerSub.method(:puts).owner]
OwnerBase.extend(EmptyExt)
p [m_puts.owner, OwnerSub.method(:puts).owner]
OwnerSub.extend(EmptyExt)
p [m_puts.owner, OwnerSub.method(:puts).owner]
OwnerBase.extend(Enumerable)
p [m_puts.owner, OwnerSub.method(:puts).owner]
OwnerBase.extend(PutsExt)
p [m_puts.owner, OwnerSub.method(:puts).owner]
p o.singleton_class.ancestors.take(4).map { |x| x.singleton_class? ? :sc : x }

# Method#owner of a builtin module's method found through an extend
class CmpBase; end
class CmpSub < CmpBase; end
CmpBase.extend(Comparable)
p [CmpBase.method(:clamp).owner, CmpSub.method(:clamp).owner, CmpBase.public_method(:between?).owner]
class EnumExt; end
EnumExt.extend(Enumerable)
p [EnumExt.method(:map).owner, EnumExt.method(:map).unbind.owner, EnumExt.respond_to?(:each_slice)]

# super from a module's method that prepends the module to the class while
# the method runs: the first call goes on from the included entry
class RunB; def f = [:b]; end
module RunM
  def f
    RunC.prepend(RunM)
    [:m, *super]
  end
end
class RunC < RunB; include RunM; end
p RunC.new.f, RunC.new.f

# super from an alias of an extended module's method
module AlM; def f = [:mm, *super]; end
class AlB; def self.f = [:bb]; end
class AlC < AlB; extend AlM; end
AlC.singleton_class.alias_method(:g, :f)
p AlC.f, AlC.g

# a chain of 130 subclasses, then an extend on the last
class DeepRoot; def self.cm = :ok; end
deep = DeepRoot
130.times { deep = Class.new(deep) }
deep_mod = Module.new
p deep.cm
deep.extend(deep_mod)
p deep.cm, deep.is_a?(Class), deep.is_a?(Module), deep.is_a?(deep_mod)

# super to a singleton method that undef_method removed
class UnC; def self.new(*) = :own; end
class << UnC; undef_method :new; end
module UnP; def new(*) = [:p, (super rescue $!.class), defined?(super)]; end
UnC.singleton_class.prepend(UnP)
p UnC.new

# the same after 70 classes that include and prepend one module each
70.times do
  dup_mod = Module.new
  Class.new { include dup_mod; prepend dup_mod }
end
class Run2B; def f = [:b]; end
module Run2M
  def f
    Run2C.prepend(Run2M)
    [:m, *super]
  end
end
class Run2C < Run2B; include Run2M; end
p Run2C.new.f, Run2C.new.f

# the module comes a second time through another module's prepend
class NestB; def f = [:b]; end
module NestM
  def f
    NestC.prepend(NestW)
    [:m, *super]
  end
end
module NestW; prepend NestM; end
class NestC < NestB; include NestM; end
p NestC.new.f, NestC.ancestors.take(5), NestC.new.f

# a chain of 130 subclasses under a class with an extended module, a class
# method that calls super, and an undef in the singleton class
module DeepExt; def ext_f = :ext; end
class DeepBase; def self.sup_f = [:base]; end
class DeepTop < DeepBase
  extend DeepExt
  def self.sup_f = [:top, *super, defined?(super)]
end
class << DeepTop; undef_method :puts; end
deep2 = DeepTop
130.times { deep2 = Class.new(deep2) }
p deep2.ext_f, deep2.sup_f, deep2.respond_to?(:puts, true)
deep2.extend(Module.new)
p deep2.ext_f, deep2.sup_f, deep2.respond_to?(:puts, true)

# super from a module prepended to a singleton class goes on to a method
# the program defines in Class, and stops at an undef there
class Class; def tail_zz = [:class]; end
class Module; def tail_zy = :mod; end
class Class; undef_method :tail_zy; end
module TailZ
  def tail_zz = [:zz, *super]
  def tail_zy = [:zy, (super rescue $!.class), defined?(super)]
end
class TailC; end
TailC.singleton_class.prepend(TailZ)
p TailC.tail_zz, TailC.tail_zy

# NoMethodError of a super with no method: name, args and receiver
module MetaP
  def new(*) = (super rescue [$!.class, $!.name, $!.args, $!.receiver, $!.message])
end
class MetaC; def self.new(*) = :own; end
class << MetaC; undef_method :new; end
MetaC.singleton_class.prepend(MetaP)
p MetaC.new(1)
module MetaI
  def nosuch(*) = (super rescue [$!.class, $!.name, $!.args, $!.receiver.class, $!.message])
end
class MetaD; include MetaI; end
p MetaD.new.nosuch(2)

# more extensions of one class than the 128 entries of a segment
module ManyF; def many_f = :f; end
class ManyC; end
ManyC.extend(ManyF)
200.times { ManyC.extend(Module.new) }
p ManyC.many_f, ManyC.singleton_class.include?(ManyF), ManyC.singleton_class.ancestors.size > 200

# a subclass keeps its extension when the superclass extends the module later
module LaterM; def later_f = [:m, *super]; end
class LaterB; def self.later_f = [:b]; end
class LaterC < LaterB; end
LaterC.extend(LaterM)
p LaterC.later_f
LaterB.extend(LaterM)
p LaterC.later_f, LaterB.later_f, LaterC.singleton_class.ancestors.take(4)
module LaterN; def later_g; LaterB.extend(LaterN); [:n, *super]; end; end
class LaterB; def self.later_g = [:b]; end
LaterC.extend(LaterN)
p LaterC.later_g, LaterC.later_g

# a method that the program replaces while it runs: super goes on from its entry
module ReplP
  def repl_f
    ReplP.send(:define_method, :repl_f) { :new }
    [defined?(super), super()]
  end
end
class ReplC; def self.repl_f = :c; end
ReplC.singleton_class.prepend(ReplP)
p ReplC.repl_f, ReplC.repl_f

# an alias in the singleton class of a method of a prepended module, and
# an alias of the module, extended and prepended
class AlPreC; def self.alp_f = [:c]; end
module AlPreM; def alp_f = [:m, *super]; end
AlPreC.singleton_class.prepend(AlPreM)
AlPreC.singleton_class.send(:alias_method, :alp_g, :alp_f)
p AlPreC.alp_f, AlPreC.alp_g
module AlBoth; def alb_h = [:a, *super]; alias_method :alb_k, :alb_h; end
class AlBothD; def self.alb_h = [:d]; end
AlBothD.extend(AlBoth)
AlBothD.singleton_class.prepend(AlBoth)
p AlBothD.alb_h, AlBothD.alb_k

# the listings of a class under more than 128 superclasses
class DeepListRoot; def self.deep_list_f = :f; end
deep_list = DeepListRoot
130.times { deep_list = Class.new(deep_list) }
p deep_list.deep_list_f, deep_list.singleton_methods.include?(:deep_list_f),
  deep_list.public_methods.include?(:deep_list_f),
  deep_list.singleton_class.public_instance_methods.include?(:deep_list_f), deep_list.singleton_methods(false)

# a singleton method of a builtin class comes before a module that it extends
io_select_owner = IO.method(:select).owner
IO.extend(Enumerable)
p IO.method(:select).owner == io_select_owner

# the super of an alias of new, to the builtin new
module AlNewM
  def new(*a) = super
  alias_method :al_build, :new
end
class AlNewC; def initialize(x = 0) = @x = x; attr_reader :x; end
AlNewC.singleton_class.prepend(AlNewM)
p AlNewC.new(1).x, AlNewC.al_build(2).class, AlNewC.al_build(3).x

# a super with no method, from an alias: the error has the name of the
# method that the alias copies
module AlMissM
  def al_zork = super
  alias_method :al_zap, :al_zork
end
class AlMissC; include AlMissM; end
class AlMissD; extend AlMissM; end
p((AlMissC.new.al_zap rescue [$!.name, $!.message]), (AlMissD.al_zap rescue [$!.name, $!.message]))

# a method 64 includes under an extended module, and under an included one
nest_mods = [Module.new { def nest_f = :deep }]
64.times { m = Module.new; m.include(nest_mods.last); nest_mods << m }
class NestC; end
NestC.extend(nest_mods.last)
class NestD; end
NestD.include(nest_mods.last)
p NestC.nest_f, NestC.singleton_class.include?(nest_mods.first), NestD.new.nest_f

# a module that another extended module includes while its method runs
module ReachW; end
module ReachM; def reach_f; ReachW.include(ReachM); [:m, *super]; end; end
class ReachB; def self.reach_f = [:b]; end
class ReachC < ReachB; end
ReachC.extend(ReachM)
ReachC.extend(ReachW)
p ReachC.reach_f, ReachC.reach_f, ReachC.singleton_class.ancestors.take(4)

# a method that removes itself while it runs
module GoneP
  def gone_f
    GoneP.send(:remove_method, :gone_f)
    [defined?(super), super()]
  end
end
class GoneC; def self.gone_f = :c; end
GoneC.singleton_class.prepend(GoneP)
p GoneC.gone_f, GoneC.gone_f

# a second extend of a module that is past the 128 entries, and the order
# of a singleton class and a module there
module FarFirst; def far_f = :first; end
module FarSecond; def far_f = :second; end
class FarC; end
FarC.extend(FarFirst)
FarC.extend(FarSecond)
126.times { FarC.extend(Module.new) }
p FarC.far_f
FarC.extend(FarFirst)
p FarC.far_f, FarC.singleton_class < FarFirst, FarC.singleton_class <= FarFirst, FarFirst > FarC.singleton_class,
  FarC.singleton_class <=> FarFirst

# a module prepended to a singleton class and included in Class
class Module; def tail_twice = [:mod]; end
module TailTwice; def tail_twice = [:m, *super]; end
class TailTwiceC; def self.tail_twice = [:c, *super]; end
TailTwiceC.singleton_class.prepend(TailTwice)
class Class; include TailTwice; end
p TailTwiceC.tail_twice

# defined?(super) for the inherited hook, which Class answers
module HookH; def inherited(child) = ($hook_h = [defined?(super), super]); end
class HookC; end
HookC.singleton_class.prepend(HookH)
class HookD < HookC; end
p $hook_h

# 128 nested prepends: the method of the class and a top-level def stay
# in reach.
def r5_top = :top
r5_mods = (0...128).map { Module.new }
(1...128).each { |i| r5_mods[i - 1].prepend(r5_mods[i]) }
class R5Deep; def own = :own; end
R5Deep.prepend(r5_mods[0])
p R5Deep.new.own, R5Deep.new.send(:r5_top)

# A module that a running method includes into an older mixin by a new
# way: the modules under it keep their generation too.
module R5Leaf; end
module R5Parent; include R5Leaf; end
module R5Wrapper; end
class R5B; def self.f = [:base]; end
class R5C < R5B; end
R5C.extend(R5Parent)
R5C.extend(R5Wrapper)
module R5Leaf
  def f
    R5Wrapper.include(R5Parent)
    [:leaf, *super]
  end
end
p R5C.f, R5C.f

# A Method keeps the entry that method(:f) found, past a later prepend.
class R5MB; def self.f = [:b]; end
module R5MM; def f = [:m, *super]; end
class R5MC < R5MB; end
R5MC.extend(R5MM)
r5_saved = R5MC.method(:f)
R5MC.singleton_class.prepend(R5MM)
p r5_saved.call, R5MC.method(:f).call, R5MC.f

# inherited is a hook of Class: a module has no default to call.
module R5H
  def inherited(child)
    $r5_d = defined?(super)
    super
  end
end
module R5R; end
R5R.singleton_class.prepend(R5H)
p((R5R.inherited(1) rescue $!.class), $r5_d)
class R5K; end
R5K.singleton_class.prepend(R5H)
p R5K.inherited(1), $r5_d
