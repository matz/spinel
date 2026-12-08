# Singleton extend/prepend chaining, visibility replacement on alias copies,
# late-prepend guarding across intermediate calls, extend-then-prepend of the
# same module, and method-body builtin singleton_class mixin return values.

module LateA
  def value = :a
end
module LateB
  def value = :b
end
$late_log = []
class LateEvalC
  LateEvalC.class_eval do
    prepend LateA
    $late_log << LateEvalC.new.value
    prepend LateB
    $late_log << LateEvalC.new.value
  end
end
p $late_log

module P0;  def deep = [0, super]; end
module P1;  def deep = [1, super]; end
module P2;  def deep = [2, super]; end
module P3;  def deep = [3, super]; end
module P4;  def deep = [4, super]; end
module P5;  def deep = [5, super]; end
module P6;  def deep = [6, super]; end
module P7;  def deep = [7, super]; end
module P8;  def deep = [8, super]; end
module P9;  def deep = [9, super]; end
module P10; def deep = [10, super]; end
module P11; def deep = [11, super]; end
module P12; def deep = [12, super]; end
module P13; def deep = [13, super]; end
module P14; def deep = [14, super]; end
module P15; def deep = [15, super]; end
module P16; def deep = [16, super]; end
module P17; def deep = [17, super]; end
module P18; def deep = [18, super]; end
module P19; def deep = [19, super]; end
module P20; def deep = [20, super]; end
module P21; def deep = [21, super]; end
module P22; def deep = [22, super]; end
module P23; def deep = [23, super]; end
module P24; def deep = [24, super]; end
module P25; def deep = [25, super]; end
module P26; def deep = [26, super]; end
module P27; def deep = [27, super]; end
module P28; def deep = [28, super]; end
module P29; def deep = [29, super]; end
module P30; def deep = [30, super]; end
module P31; def deep = [31, super]; end
module P32; def deep = [32, super]; end
module P33; def deep = [33, super]; end
module DeepExt
  def deep = :ext
end
class DeepChainC
  def self.deep = :own
  class << self
    prepend P0
    prepend P1
    prepend P2
    prepend P3
    prepend P4
    prepend P5
    prepend P6
    prepend P7
    prepend P8
    prepend P9
    prepend P10
    prepend P11
    prepend P12
    prepend P13
    prepend P14
    prepend P15
    prepend P16
    prepend P17
    prepend P18
    prepend P19
    prepend P20
    prepend P21
    prepend P22
    prepend P23
    prepend P24
    prepend P25
    prepend P26
    prepend P27
    prepend P28
    prepend P29
    prepend P30
    prepend P31
    prepend P32
    prepend P33
  end
  extend DeepExt
end
p DeepChainC.deep.flatten.last

class BaseOwn
  def self.x = :base
end
module PrepOwn
  def x = [:p, super]
end
module ExtOwn
  def x = :extended
end
class SubOwn < BaseOwn
  def self.x = [:c, super]
  class << self
    prepend PrepOwn
  end
end
p SubOwn.x
class SubOwn
  extend ExtOwn
end
p SubOwn.x

module VisPrep
  def value = :p
end
module VisExt1
  def value = :e1
  alias other value
  private :other
end
module VisExt2
  def value = :e2
  alias other value
end
class VisC
  class << self
    prepend VisPrep
  end
  extend VisExt1
  extend VisExt2
end
p [VisC.value, VisC.other]

module SameM
  def f = "M>" + super
end
class SameC
  def self.f = "C"
  extend SameM
end
p SameC.f
SameC.singleton_class.prepend(SameM)
p SameC.f
class SameD
  def self.f = "D"
  singleton_class.prepend(SameM)
end
p SameD.f
SameD.extend(SameM)
p SameD.f

module BsmInc
  def bsm_inc_tag = :bsm_inc
end
module BsmPrep
  def bsm_prep_tag = :bsm_prep
end
def bsm_setup_unboxed
  Process.singleton_class.include(BsmInc)
end
def bsm_setup_boxed(flag)
  return nil unless flag
  ::GC.singleton_class.prepend(BsmPrep)
end
r_inc = bsm_setup_unboxed
p [r_inc == Process.singleton_class, r_inc.is_a?(Class), Process.bsm_inc_tag]
r_prep = bsm_setup_boxed(true)
p [r_prep == GC.singleton_class, bsm_setup_boxed(false), GC.bsm_prep_tag]

$ce_self_log = []
module CeSelfM
  def self.included(base)
    $ce_self_log << base
  end
  def ce_self_val = :ce_ok
end
class CeSelfC
  class_eval do
    self.include(CeSelfM)
  end
end
p [$ce_self_log, CeSelfC.new.ce_self_val]
