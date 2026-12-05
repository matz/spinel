# Class-body `unless method_defined?` / `unless public_method_defined?` guards
# are deferred to the scope walk so class-body macros, mixins, undefs, and
# visibility changes ahead of each guard are resolved in execution order.

# 1 & 2: class-body macros before and after guards (with mid-body read)
class Base
  def self.flag(n) = define_method(n) { 1 }
end
class Foo < Base
  flag :a
  def a = 2 unless method_defined?(:a)
  def b = 3 unless method_defined?(:b)
  p [:mid_b, new.b]
  flag :b
end
p [:macro, Foo.new.a, Foo.new.b]

# 3: String arg and explicit self.method_defined?
class FooStr < Base
  flag "s1"
  def s1 = 99 unless self.method_defined?("s1")
  def s2 = 42 unless self.method_defined?("s2")
end
p [:str_self, FooStr.new.s1, FooStr.new.s2]

# 4 & 5: include/prepend before guard
module MixA
  def ma = :from_mix_a
end
module PrepA
  def pa = :from_prep_a
end
class MixHost
  include MixA
  prepend PrepA
  def ma = :own_ma unless method_defined?(:ma)
  def pa = :own_pa unless method_defined?(:pa)
  def mc = :own_mc unless method_defined?(:mc)
end
p [:mixin, MixHost.new.ma, MixHost.new.pa, MixHost.new.mc]

# 6 & 7: protected vs public_method_defined?, private + public
class VisHost
  protected def r1 = :prot1
  def r1 = :over1 unless method_defined?(:r1)
  protected def r2 = :prot2
  def r2 = :over2 unless public_method_defined?(:r2)
  private def p1 = :priv1
  def p1 = :over_p1 unless method_defined?(:p1)
  private def p2 = :priv2
  public :p2
  def p2 = :over_p2 unless public_method_defined?(:p2)
  def check = [r1, r2, p1, p2]
end
p [:vis, VisHost.new.check, VisHost.new.r2]

# 8 & 9: private :to_s and undef :to_s before guard
class PrivToS
  private :to_s
  def to_s = "priv_replaced" unless method_defined?(:to_s)
end
class UndefToS
  undef :to_s
  def to_s = "undef_replaced" unless method_defined?(:to_s)
end
p [:builtin_hide, PrivToS.new.to_s, UndefToS.new.to_s]

# 10: BasicObject subclass
class Blank < BasicObject
  def to_s = "blank_to_s" unless method_defined?(:to_s)
  def equal?(o) = :bad unless method_defined?(:equal?)
end
bl = Blank.new
p [:blank, bl.to_s, bl.equal?(bl)]

# 11: Hash subclass
class SubHash < Hash
  def fetch(k) = :bad unless method_defined?(:fetch)
  def custom_h = :good unless method_defined?(:custom_h)
end
sh = SubHash.new
sh[:k] = 7
p [:subhash, sh.fetch(:k), sh.custom_h]

# 12: Exhaustive if/else before guard (and unrelated guard after conditional def)
class ExhaustHost
  if ARGV.empty?
    def e1 = :ex_yes
  else
    def e1 = :ex_no
  end
  def e1 = :ex_bad unless method_defined?(:e1)
  def e2 = :e2_ok unless method_defined?(:e2)
end
p [:exhaust, ExhaustHost.new.e1, ExhaustHost.new.e2]

# 13: Custom self.method_defined? override
class CustomMD
  def self.method_defined?(_n) = false
  def x = :orig
  def x = :overridden unless method_defined?(:x)
end
p [:custom_md, CustomMD.new.x]

# 14: Multi-statement guarded body
class MultiHost
  unless method_defined?(:m1)
    def m1 = 10
    def m2 = 20
  end
end
p [:multi, MultiHost.new.m1, MultiHost.new.m2]

# 15: Top-level K.include(M) before class K reopen with guard
module TopMix
  def tm = :from_top_mix
end
class TopTarget
end
TopTarget.include(TopMix)
class TopTarget
  def tm = :bad_top unless method_defined?(:tm)
end
p [:top_inc, TopTarget.new.tm]

# 16: Module body guard with included sub-module
module SubM
  def sm = :from_sub_m
end
module OuterM
  include SubM
  def sm = :bad_outer unless method_defined?(:sm)
  def om = :good_outer unless method_defined?(:om)
end
class ModUser
  include OuterM
end
p [:mod_guard, ModUser.new.sm, ModUser.new.om]

# 17: Class body return value with deferred guard (LW_CLASS_BODY_VALUES)
v1 = class ValHost
  def vm = 1 unless method_defined?(:vm)
end
v2 = class ValHost
  def vm = 2 unless method_defined?(:vm)
end
p [:val, v1, v2, ValHost.new.vm]

# 18: Runtime-dynamic custom self.method_defined? with lone def in arm
class CustomDyn
  def self.method_defined?(_n) = ARGV.empty?
  def dyn_m = :dyn_ok unless method_defined?(:dyn_m)
end
p [:custom_dyn, (CustomDyn.new.dyn_m rescue $!.class)]

# 19: Reopened BasicObject must not shadow builtin Kernel#puts on Object subclasses
class BasicObject
  def puts(*_a) = :bo_puts
end
class KernelOrderHost
  def puts(*_a) = :own_puts unless public_method_defined?(:puts)
end
p [:kernel_order, KernelOrderHost.new.puts]

# 20: Object#remove_method over a top-level public def
def top_rm_m = :top_orig
public :top_rm_m
class Object
  remove_method :top_rm_m
end
class AfterObjRm
  def top_rm_m = :after_rm unless method_defined?(:top_rm_m)
end
p [:after_obj_rm, AfterObjRm.new.top_rm_m]
