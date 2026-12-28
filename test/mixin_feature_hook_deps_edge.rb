# Edge cases for concern feature hooks: non-ASCII names, long nested paths,
# duplicate leading appends, extend_object before extended, shadowed loop param,
# array reset by a second extend, builtin/scoped/invalid constants in
# const_defined?, conditional extended setters, extra block params, diamond
# ancestry checks, instance_variable_defined? after extend, and plain begin.

# 1. Non-ASCII dependency constant path (ÉDep).
module UtfConcern
  def self.extended(base)
    base.instance_variable_set(:@_utf_deps, [])
  end
  def append_features(base)
    if base.instance_variable_defined?(:@_utf_deps)
      base.instance_variable_get(:@_utf_deps) << self
      false
    else
      return false if base < self
      @_utf_deps.each { |dep| base.include(dep) }
      super
      base.extend const_get(:ClassMethods) if const_defined?(:ClassMethods)
    end
  end
end
module ÉDep
  extend UtfConcern
  module ClassMethods
    def é_cm = :é_cm
  end
  def é_m = :é_m
end
module UtfMid
  extend UtfConcern
  include ÉDep
end
class UtfA
  include UtfMid
end
p UtfA.é_cm, UtfA.new.é_m, UtfA.include?(ÉDep)

# 2. Two leading appends at one mixin site both survive and replay in order.
$dup_events = []
module DupConcern
  def self.extended(base)
    base.instance_variable_set(:@_dup_deps, [])
  end
  def prepend_features(base)
    if base.instance_variable_defined?(:@_dup_deps)
      base.instance_variable_get(:@_dup_deps).unshift(self)
      base.instance_variable_get(:@_dup_deps).unshift(self)
      false
    else
      @_dup_deps.each { |dep| base.prepend(dep) }
      super
    end
  end
end
module DupDep
  extend DupConcern
  def self.prepended(base)
    $dup_events << base
  end
end
module DupOuter
  extend DupConcern
  prepend DupDep
end
class DupA
  prepend DupOuter
end
p $dup_events, DupOuter.instance_variable_get(:@_dup_deps)

# 3. extend_object runs before the current extend's extended initializer.
$seed_log = []
module Seed
  def self.extended(base)
    base.instance_variable_set(:@_seed_deps, [])
  end
  def self.extend_object(base)
    $seed_log << base.instance_variable_defined?(:@_seed_deps)
    super
  end
end
module SeedM
  extend Seed
  extend Seed
end
p $seed_log, SeedM.instance_variable_defined?(:@_seed_deps)

# 4. Dependency loop whose block parameter shadows the hook parameter is rejected.
module ShadowConcern
  def self.extended(base)
    base.instance_variable_set(:@_sh_deps, [])
  end
  def append_features(base)
    if base.instance_variable_defined?(:@_sh_deps)
      base.instance_variable_get(:@_sh_deps) << self
      false
    else
      @_sh_deps.each { |base| base.include(base) }
      super
      base.extend const_get(:ClassMethods) if const_defined?(:ClassMethods)
    end
  end
end
module ShadowDep
  extend ShadowConcern
  module ClassMethods
    def sh_dep_cm = :sh_dep_cm
  end
end
module ShadowMid
  extend ShadowConcern
  include ShadowDep
end
class ShadowA
  begin
    include ShadowMid
  rescue ArgumentError
  end
end
p ShadowA.respond_to?(:sh_dep_cm)

# 5. Second extend resets the dependency array; notes before the reset are not replayed.
module ResetConcern
  def self.extended(base)
    base.instance_variable_set(:@_rst_deps, [])
  end
  def prepend_features(base)
    if base.instance_variable_defined?(:@_rst_deps)
      base.instance_variable_get(:@_rst_deps).unshift(self)
      false
    else
      return false if base < self
      @_rst_deps.each { |dep| base.prepend(dep) }
      super
      base.extend const_get(:ClassMethods) if const_defined?(:ClassMethods)
    end
  end
end
module ResetDep1
  extend ResetConcern
  module ClassMethods
    def dep1_cm = :dep1_cm
  end
end
module ResetDep2
  extend ResetConcern
  module ClassMethods
    def dep2_cm = :dep2_cm
  end
end
module ResetOuter
  extend ResetConcern
  prepend ResetDep1
  extend ResetConcern
  prepend ResetDep2
  module ClassMethods
    def outer_cm = :outer_cm
  end
end
class ResetA
  prepend ResetOuter
end
p ResetOuter.instance_variable_get(:@_rst_deps)
p ResetA.include?(ResetDep1), ResetA.include?(ResetDep2), ResetA.respond_to?(:dep1_cm), ResetA.dep2_cm, ResetA.outer_cm

# 5b. Conditional second extend declines static replay.
$cond_reset = true
module CondResetOuter
  extend ResetConcern
  prepend ResetDep1
  extend ResetConcern if $cond_reset
end
class CondResetA
  prepend CondResetOuter
end
p CondResetOuter.instance_variable_get(:@_rst_deps), CondResetA.include?(ResetDep1), CondResetA.respond_to?(:dep1_cm)

# 6. Builtin constants (Object, runtime, and mixed-in Math) are not folded as absent.
$bc_log = []
module BuiltinConstM
  include Math
  def self.append_features(base)
    $bc_log << :string if const_defined?(:String)
    $bc_log << :stdin if const_defined?(:STDIN)
    $bc_log << :ruby_ver if const_defined?(:RUBY_VERSION)
    $bc_log << :pi if const_defined?(:PI)
    $bc_log << :missing if const_defined?(:NoSuchConstXYZ)
    super
  end
end
class BuiltinConstC
  include BuiltinConstM
end
p $bc_log

# 7. Nested dependency name longer than 256 bytes is not truncated.
module LongOuterAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAA
  module LongDepBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBB
    extend UtfConcern
    module ClassMethods
      def long_cm = :long_cm
    end
    def long_m = :long_m
  end
end
module LongMid
  extend UtfConcern
  include LongOuterAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAA::LongDepBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBB
end
class LongA
  include LongMid
end
p LongA.long_cm, LongA.new.long_m, LongOuterAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAA::LongDepBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBB.name.bytesize

# 8. Conditional or overridden extended hook must not fold instance_variable_defined?.
$cseed_init = false
$cseed_log = []
module CondSeed
  def self.extended(base)
    base.instance_variable_set(:@_cseed_deps, []) if $cseed_init
  end
  def append_features(base)
    $cseed_log << (base.instance_variable_defined?(:@_cseed_deps) ? :yes : :no)
    if base.instance_variable_defined?(:@_cseed_deps)
      $cseed_log << :if_yes
    else
      $cseed_log << :if_no
    end
    super
  end
end
module CondSeedM
  extend CondSeed
end
module CondSeedB
  extend CondSeed
  include CondSeedM
end
$rseed_skip = true
module RetSeed
  def self.extended(base)
    return if $rseed_skip
    base.instance_variable_set(:@_rseed_deps, [])
  end
  def append_features(base)
    if base.instance_variable_defined?(:@_rseed_deps)
      $cseed_log << :ret_yes
    else
      $cseed_log << :ret_no
    end
    super
  end
end
module RetSeedM
  extend RetSeed
end
module RetSeedB
  extend RetSeed
  include RetSeedM
end
p $cseed_log

# 9. Dependency loop with extra keyword block parameter declines unrolling.
module KwConcern
  def self.extended(base)
    base.instance_variable_set(:@_kw_deps, [])
  end
  def append_features(base)
    if base.instance_variable_defined?(:@_kw_deps)
      base.instance_variable_get(:@_kw_deps) << self
      false
    else
      return false if base < self
      @_kw_deps.each { |dep, needed:| base.include(dep) }
      super
      base.extend const_get(:ClassMethods) if const_defined?(:ClassMethods)
    end
  end
end
module KwDep
  extend KwConcern
  module ClassMethods
    def kw_dep_cm = :kw_dep_cm
  end
end
module KwMid
  extend KwConcern
  include KwDep
end
class KwA
  begin
    include KwMid
  rescue ArgumentError
  end
end
p KwA.respond_to?(:kw_dep_cm)

# 10. 16-level diamond of 33 modules visits each shared module once.
$dia_log = []
module Dia0; end
module Dia1; include Dia0; end
module Dia2; include Dia0; end
module Dia3; include Dia1; include Dia2; end
module Dia4; include Dia1; include Dia2; end
module Dia5; include Dia3; include Dia4; end
module Dia6; include Dia3; include Dia4; end
module Dia7; include Dia5; include Dia6; end
module Dia8; include Dia5; include Dia6; end
module Dia9; include Dia7; include Dia8; end
module Dia10; include Dia7; include Dia8; end
module Dia11; include Dia9; include Dia10; end
module Dia12; include Dia9; include Dia10; end
module Dia13; include Dia11; include Dia12; end
module Dia14; include Dia11; include Dia12; end
module Dia15; include Dia13; include Dia14; end
module Dia16; include Dia13; include Dia14; end
module Dia17; include Dia15; include Dia16; end
module Dia18; include Dia15; include Dia16; end
module Dia19; include Dia17; include Dia18; end
module Dia20; include Dia17; include Dia18; end
module Dia21; include Dia19; include Dia20; end
module Dia22; include Dia19; include Dia20; end
module Dia23; include Dia21; include Dia22; end
module Dia24; include Dia21; include Dia22; end
module Dia25; include Dia23; include Dia24; end
module Dia26; include Dia23; include Dia24; end
module Dia27; include Dia25; include Dia26; end
module Dia28; include Dia25; include Dia26; end
module Dia29; include Dia27; include Dia28; end
module Dia30; include Dia27; include Dia28; end
module Dia31; include Dia29; include Dia30; end
module Dia32
  include Dia29
  include Dia30
  def self.append_features(base)
    if const_defined?(:NoSuchDiaConst)
      $dia_log << :yes
    else
      $dia_log << :no
    end
    super
  end
end
class DiaC
  include Dia31
  include Dia32
end
p $dia_log

# 11. Scoped and invalid constant names in const_defined? are not folded as absent.
module ConstNest
  Marker = 1
end
$cn_log = []
module ConstNameM
  def self.append_features(base)
    $cn_log << :scoped if const_defined?("ConstNest::Marker")
    begin
      $cn_log << :invalid if const_defined?("bad")
    rescue NameError
      $cn_log << :name_error
    end
    super
  end
end
class ConstNameC
  include ConstNameM
end
p $cn_log

# 12. instance_variable_defined? after an ancestry-changing statement stays dynamic.
module AncSeed
  def self.extended(base)
    base.instance_variable_set(:@_anc_seed, [])
  end
end
$anc_ivd_log = []
module AncIvdHook
  def self.append_features(base)
    base.extend(AncSeed)
    $anc_ivd_log << :initialized if base.instance_variable_defined?(:@_anc_seed)
    super
  end
end
class AncIvdC
  include AncIvdHook
end
p $anc_ivd_log

# 13. Plain begin ... end unfolds the dependency loop; begin ... rescue ... end declines.
module BegConcern
  def self.extended(base)
    base.instance_variable_set(:@_beg_deps, [])
  end
  def prepend_features(base)
    if base.instance_variable_defined?(:@_beg_deps)
      base.instance_variable_get(:@_beg_deps).unshift(self)
      false
    else
      return false if base < self
      begin
        @_beg_deps.each { |dep| base.prepend(dep) }
      end
      super
    end
  end
end
module BegDep
  extend BegConcern
  def tag = [:beg_dep, super]
end
module BegMid
  extend BegConcern
  prepend BegDep
  def tag = [:beg_mid, super]
end
class BegC
  prepend BegMid
  def tag = :beg_c
end
p BegC.new.tag

# 14. extended raising before instance_variable_set inside a rescue modifier.
$abort_ext = true
def maybe_abort_ext
  raise "stop" if $abort_ext
end
module AbortExtConcern
  def self.extended(base)
    maybe_abort_ext
    base.instance_variable_set(:@_ab_deps, [])
  end
  def append_features(base)
    if base.instance_variable_defined?(:@_ab_deps)
      base.instance_variable_get(:@_ab_deps) << self
      false
    else
      return false if base < self
      @_ab_deps.each { |dep| base.include(dep) }
      super
    end
  end
end
module AbortExtDep
  $abort_ext = false
  extend AbortExtConcern
  def ab_dep_m = :ab_dep
end
$abort_ext = true
module AbortExtM
  extend AbortExtConcern
end rescue nil
module AbortExtM
  include AbortExtDep
end
p [AbortExtM.instance_variable_defined?(:@_ab_deps), AbortExtM.ancestors.include?(AbortExtDep)]

# 15. One-statement extended skipped by a raise inside a rescue modifier.
$skip_resc_ext = true
module RescModConcern
  def self.extended(base)
    base.instance_variable_set(:@_rm_deps, [])
  end
  def append_features(base)
    if base.instance_variable_defined?(:@_rm_deps)
      base.instance_variable_get(:@_rm_deps) << self
      false
    else
      return false if base < self
      @_rm_deps.each { |dep| base.include(dep) }
      super
    end
  end
end
module RescModDep
  extend RescModConcern
  def rm_dep_m = :rm_dep
end
module RescModM
  raise "stop" if $skip_resc_ext
  extend RescModConcern
end rescue nil
module RescModM
  include RescModDep
end
p [RescModM.instance_variable_defined?(:@_rm_deps), RescModM.ancestors.include?(RescModDep)]

# 16. Direct call to extended after a recorded append declines stale replay.
module DirExtConcern
  def self.extended(base)
    base.instance_variable_set(:@_de_deps, [])
  end
  def prepend_features(base)
    if base.instance_variable_defined?(:@_de_deps)
      base.instance_variable_get(:@_de_deps).unshift(self)
      false
    else
      return false if base < self
      @_de_deps.each { |dep| base.prepend(dep) }
      super
    end
  end
end
module DirExtDep
  extend DirExtConcern
  def tag = [:de_dep, super]
end
module DirExtOuter
  extend DirExtConcern
  prepend DirExtDep
  DirExtConcern.extended(DirExtOuter)
  def tag = [:de_outer, super]
end
class DirExtC
  prepend DirExtOuter
  def tag = :de_c
end
p [DirExtOuter.instance_variable_get(:@_de_deps), DirExtC.new.tag, DirExtC < DirExtDep]

# 17. Singleton-class include does not run extended or initialize the ivar.
$sc_inc_log = []
module ScIncSeed
  def self.extended(base)
    base.instance_variable_set(:@_sc_inc, [])
  end
  def append_features(base)
    if base.instance_variable_defined?(:@_sc_inc)
      $sc_inc_log << :defined
    else
      $sc_inc_log << :not_defined
    end
    super
  end
end
module ScIncDep
  extend ScIncSeed
end
module ScIncTarget
  class << self
    include ScIncSeed
  end
  include ScIncDep
end
p [$sc_inc_log, ScIncTarget.instance_variable_defined?(:@_sc_inc)]

# 18. Mixed << and unshift dependency notes replay in exact list order.
$mix_ord_log = []
module MixOrdConcern
  def self.extended(base)
    base.instance_variable_set(:@_mo_deps, [])
  end
  def append_features(base)
    if base.instance_variable_defined?(:@_mo_deps)
      base.instance_variable_get(:@_mo_deps) << self
      false
    else
      return false if base < self
      @_mo_deps.each { |dep| base.include(dep) }
      super
    end
  end
  def prepend_features(base)
    if base.instance_variable_defined?(:@_mo_deps)
      base.instance_variable_get(:@_mo_deps).unshift(self)
      false
    else
      return false if base < self
      @_mo_deps.each { |dep| base.prepend(dep) }
      super
    end
  end
end
module MoA; extend MixOrdConcern; def self.included(b); $mix_ord_log << :A; end; end
module MoB; extend MixOrdConcern; def self.included(b); $mix_ord_log << :B; end; end
module MoC; extend MixOrdConcern; def self.included(b); $mix_ord_log << :C; end; end
module MoD; extend MixOrdConcern; def self.included(b); $mix_ord_log << :D; end; end
module MoOuter
  extend MixOrdConcern
  include MoA
  prepend MoB
  include MoC
  prepend MoD
end
class MoK
  include MoOuter
end
p [MoOuter.instance_variable_get(:@_mo_deps), $mix_ord_log]

# 19. Constant guard stays dynamic after an earlier statement changes lookup.
$cd_log = []
module CdProvider
  module CdMarker
    def cd_m = :cd_ok
  end
end
module CdHook
  def self.append_features(base)
    self.include CdProvider
    $cd_log << :present if const_defined?(:CdMarker)
    super
  end
end
class CdK
  include CdHook
end
p $cd_log

# 20. const_get checks receiver's own constants ahead of prepended modules.
module CpProvider
  module CpMarker
    def cp_which = :from_provider
  end
  module CpOnlyProv
    def cp_only = :only_provider
  end
end
module CpOwn
  prepend CpProvider
  module CpMarker
    def cp_which = :from_own
  end
  def self.append_features(base)
    super
    base.extend const_get(:CpMarker) if const_defined?(:CpMarker)
  end
end
module CpFallback
  prepend CpProvider
  def self.append_features(base)
    super
    base.extend const_get(:CpOnlyProv) if const_defined?(:CpOnlyProv)
  end
end
class CpK1
  include CpOwn
end
class CpK2
  include CpFallback
end
p [CpK1.cp_which, CpK2.cp_only]

# 21. Empty extended hook in multi-module extend does not retag prior span.
module EmptyExt
  def self.extended(base)
    if base.instance_variable_defined?(:@_empty_ext_never)
      puts :never
    end
  end
end
module MultiExtSeed
  def self.extended(base)
    base.instance_variable_set(:@_me_deps, [])
  end
  def append_features(base)
    if base.instance_variable_defined?(:@_me_deps)
      base.instance_variable_get(:@_me_deps) << self
      false
    else
      return false if base < self
      @_me_deps.each { |dep| base.include(dep) }
      super
      base.extend const_get(:ClassMethods) if const_defined?(:ClassMethods)
    end
  end
end
module MultiExtDep
  extend MultiExtSeed
  module ClassMethods
    def me_cm = :me_cm
  end
end
module MultiExtMid
  extend EmptyExt, MultiExtSeed
  include MultiExtDep
end
class MultiExtK
  include MultiExtMid
end
p [MultiExtK.me_cm, MultiExtMid.instance_variable_get(:@_me_deps)]

# 22. Dependency loop mutating the concern's ancestors marks constant lookup dirty.
$dep_mut_log = []
module DmOldProv; module ClassMethods; def which = :old; end; end
module DmNewProv; module ClassMethods; def which = :new; end; end
module DmConcern
  def self.extended(base) = base.instance_variable_set(:@_dm_deps, [])
  def prepend_features(base)
    if base.instance_variable_defined?(:@_dm_deps)
      base.instance_variable_get(:@_dm_deps).unshift(self); false
    else
      @_dm_deps.each { |d| base.prepend(d) }
      super
      $dep_mut_log << (const_get(:ClassMethods) == DmNewProv::ClassMethods) if const_defined?(:ClassMethods)
    end
  end
end
module DmDep; extend DmConcern; end
module DmOuter
  extend DmConcern
  include DmOldProv
  prepend DmDep
end
module DmDep
  def self.prepended(base); DmOuter.include(DmNewProv); end
end
class DmK; prepend DmOuter; end

module DmDep2; extend DmConcern; end
module DmOuter2
  extend DmConcern
  prepend DmDep2
end
module DmDep2
  def self.prepended(base); DmOuter2.include(DmNewProv); end
end
class DmK2; prepend DmOuter2; end
p $dep_mut_log

# 23. Unrelated class instance methods with dynamic send or bare extended do not block folding.
class UnrelatedSend
  def call_it(m); send(m); end
  def extended(x) = x
  def bar = extended(1)
end
module RelConcern
  def self.extended(base) = base.instance_variable_set(:@_rc_deps, [])
  def append_features(base)
    if base.instance_variable_defined?(:@_rc_deps)
      base.instance_variable_get(:@_rc_deps) << self; false
    else
      return false if base < self
      @_rc_deps.each { |d| base.include(d) }
      super
      base.extend const_get(:ClassMethods) if const_defined?(:ClassMethods)
    end
  end
end
module RelDep
  extend RelConcern
  module ClassMethods; def rc_dep_cm = :rc_dep_cm; end
end
module RelMid
  extend RelConcern
  include RelDep
  module ClassMethods; def rc_mid_cm = :rc_mid_cm; end
end
class RelK
  include RelMid
end
p [RelK.rc_dep_cm, RelK.rc_mid_cm, UnrelatedSend.new.bar]

# 24. Indirect call to extended via method(:extended).call declines stale replay.
module MethExtSeed
  def self.extended(base) = base.instance_variable_set(:@_me2_deps, [])
  def prepend_features(base)
    if base.instance_variable_defined?(:@_me2_deps)
      base.instance_variable_get(:@_me2_deps).unshift(self); false
    else
      return false if base < self
      @_me2_deps.each { |d| base.prepend(d) }
      super
    end
  end
end
module MethExtDep; extend MethExtSeed; def tag = [:me2_dep, super]; end
module MethExtOuter
  extend MethExtSeed
  prepend MethExtDep
  MethExtSeed.method(:extended).call(MethExtOuter)
  def tag = [:me2_outer, super]
end
class MethExtC; prepend MethExtOuter; def tag = :me2_c; end
p [MethExtOuter.instance_variable_get(:@_me2_deps), MethExtC.new.tag, MethExtC < MethExtDep]

# 25. Singleton alias of extended called after append declines stale replay.
module AliasExtSeed
  def self.extended(base) = base.instance_variable_set(:@_ae2_deps, [])
  def prepend_features(base)
    if base.instance_variable_defined?(:@_ae2_deps)
      base.instance_variable_get(:@_ae2_deps).unshift(self); false
    else
      return false if base < self
      @_ae2_deps.each { |d| base.prepend(d) }
      super
    end
  end
end
class << AliasExtSeed
  alias reset_deps extended
end
module AliasExtDep; extend AliasExtSeed; def tag = [:ae2_dep, super]; end
module AliasExtOuter
  extend AliasExtSeed
  prepend AliasExtDep
  AliasExtSeed.reset_deps(AliasExtOuter)
  def tag = [:ae2_outer, super]
end
class AliasExtC; prepend AliasExtOuter; def tag = :ae2_c; end
p [AliasExtOuter.instance_variable_get(:@_ae2_deps), AliasExtC.new.tag, AliasExtC < AliasExtDep]

# 26. remove_const prevents folding const_defined? and const_get for that constant.
module RmConstMod
  module RmToken
    def rm_tok = :rm_tok
  end
  begin
    remove_const(:RmToken)
  rescue NoMethodError
  end
  def self.append_features(base)
    base.extend const_get(:RmToken) if const_defined?(:RmToken)
    super
  end
end
class RmConstC
  include RmConstMod
end
p RmConstC.respond_to?(:rm_tok)

# 27. Block argument on a const_get mixin call declines the shortcut.
module BlkCgOther; end
module BlkCgMod
  module ClassMethods
    def blk_cg_cm = :blk_cg_cm
  end
  def self.append_features(base)
    base.extend(const_get(:ClassMethods), &(base = BlkCgOther; raise RuntimeError))
    super(base)
  end
end
# (CRuby raises the RuntimeError in the hook. Where spinel cannot run the hook, the mixin raises
# NotImplementedError instead of leaving it unrun: either way the class gets no ClassMethods.)
class BlkCgTarget
  begin
    include BlkCgMod
  rescue RuntimeError, NotImplementedError
  end
end
p BlkCgTarget.respond_to?(:blk_cg_cm)
