# Method-body `alias` and `alias_method` targeting a fixed user method take
# effect only when the enclosing method runs, via method version cells.

class Basic
  def initialize(v) = @v = v
  def orig(x) = @v + x
  def self.setup_am
    alias_method :am_add, :orig
  end
  def self.setup_kw
    alias kw_add orig
  end
end

class InstAliasBase
  def base_val = :from_base
  def install_alt
    alias alt_val base_val
  end
end
class InstAliasSub < InstAliasBase; end

class OverrideOwn
  def a = :new_a
  def b = :old_b
  def self.switch
    alias_method :b, :a
  end
end

class SuperBase
  def greet = "base"
  def calc(n) = n + 100
  def helper(n) = n + 1
end
class SuperChild < SuperBase
  def greet = super + "+child"
  def self.setup
    alias_method :hello, :greet
    alias_method :calc, :helper
  end
end

module ModSource
  def mod_val = :from_mod
end
class ModHost
  include ModSource
  def self.setup
    alias_method :mod_alias, :mod_val
  end
end

class CondPick
  def one = :one
  def two = :two
  def self.pick(flag)
    if flag
      alias_method :chosen, :one
    else
      alias_method :chosen, :two
    end
  end
end

class CsideHost
  class << self
    def cm_orig = :cm_val
    def setup_kw
      alias cm_kw cm_orig
    end
  end
  def self.setup_am
    class << self
      alias_method :cm_am, :cm_orig
    end
  end
end

class VisHost
  private def secret = :shh
  protected def prot = 77
  def self.setup
    alias_method :secret_copy, :secret
    alias_method :prot_copy, :prot
  end
  def reveal = secret_copy
  def read_other(o) = o.prot_copy
end

module EmptyMod; end
module UnrelMod
  def unrelated = :ok
end
class EmptyPrependHost
  def source = :class_src
  def self.install
    alias copied source
  end
end
EmptyPrependHost.prepend EmptyMod
EmptyPrependHost.prepend UnrelMod

module ShadowMod
  def source = :mod_src
end
class OwnAheadOfBodyMix
  def source = :own_src
  def self.install
    alias copied source
  end
  def self.mix
    include ShadowMod
  end
end

class BodyMixBase
  def base_src = :from_body_mix_base
end
class BodyMixChild < BodyMixBase
  def self.install
    alias copied_src base_src
  end
  def self.mix
    include UnrelMod
  end
end

def run_body_mix_cases
  OwnAheadOfBodyMix.install
  o = OwnAheadOfBodyMix.new
  r1 = o.copied
  OwnAheadOfBodyMix.mix
  OwnAheadOfBodyMix.install
  r2 = o.copied
  p [:own_ahead_body_mix, r1, r2]

  BodyMixChild.install
  c = BodyMixChild.new
  c1 = c.copied_src
  BodyMixChild.mix
  BodyMixChild.install
  p [:unrel_body_mix, c1, c.copied_src, c.unrelated]
end

b = Basic.new(10)
p [:basic_before, b.respond_to?(:am_add), Basic.method_defined?(:am_add), Basic.instance_methods(false).include?(:am_add), b.respond_to?(:kw_add)]
begin; b.am_add(1); rescue NoMethodError => e; p [:am_err, e.class]; end
begin; b.kw_add(1); rescue NoMethodError => e; p [:kw_err, e.class]; end
Basic.setup_am
p [:after_am, b.respond_to?(:am_add), Basic.method_defined?(:am_add), Basic.instance_methods(false).include?(:am_add), b.am_add(5), b.respond_to?(:kw_add)]
Basic.setup_kw
p [:after_kw, b.respond_to?(:kw_add), b.kw_add(7)]

ib = InstAliasBase.new
is = InstAliasSub.new
p [:inst_before, ib.respond_to?(:alt_val), is.respond_to?(:alt_val)]
is.install_alt
p [:inst_after, ib.respond_to?(:alt_val), is.respond_to?(:alt_val), ib.alt_val, is.alt_val,
   InstAliasBase.instance_methods(false).include?(:alt_val), InstAliasSub.instance_methods(false).include?(:alt_val)]

ov = OverrideOwn.new
p [:ov_before, ov.b]
OverrideOwn.switch
p [:ov_after, ov.b]

sc = SuperChild.new
p [:super_before, sc.respond_to?(:hello), sc.calc(9)]
SuperChild.setup
p [:super_after, sc.respond_to?(:hello), sc.hello, sc.calc(9)]

mh = ModHost.new
p [:mod_before, mh.respond_to?(:mod_alias)]
ModHost.setup
p [:mod_after, mh.respond_to?(:mod_alias), mh.mod_alias]

cp = CondPick.new
p [:cond_before, cp.respond_to?(:chosen)]
CondPick.pick(true)
p [:cond_true, cp.chosen]
CondPick.pick(false)
p [:cond_false, cp.chosen]

p [:cside_before, CsideHost.respond_to?(:cm_kw), CsideHost.respond_to?(:cm_am)]
CsideHost.setup_kw
p [:cside_kw, CsideHost.respond_to?(:cm_kw), CsideHost.cm_kw, CsideHost.respond_to?(:cm_am)]
CsideHost.setup_am
p [:cside_am, CsideHost.respond_to?(:cm_am), CsideHost.cm_am]

v1 = VisHost.new
v2 = VisHost.new
p [:vis_before, v1.respond_to?(:secret_copy), v1.respond_to?(:secret_copy, true)]
VisHost.setup
p [:vis_after, v1.respond_to?(:secret_copy), v1.respond_to?(:secret_copy, true),
   VisHost.private_method_defined?(:secret_copy), VisHost.protected_method_defined?(:prot_copy),
   v1.reveal, v1.read_other(v2)]
begin; v1.secret_copy; rescue NoMethodError => e; p [:priv_err, e.class]; end
begin; v1.prot_copy; rescue NoMethodError => e; p [:prot_err, e.class]; end

EmptyPrependHost.install
ep = EmptyPrependHost.new
p [:empty_prepend, EmptyPrependHost.public_instance_methods(false).include?(:copied), ep.copied, ep.unrelated]

run_body_mix_cases
