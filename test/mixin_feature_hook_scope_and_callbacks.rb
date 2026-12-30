$log = []

# 1. Foreign mixin spliced into target class keeps the outer module path
#    and target path even when the target defines same-named constants.
class Target
  class Target
    def inner_cls = :shadow_target
  end

  module M
    def tag = :inner
  end
end

module CbWrap
  def included(base)
    $log << [:wrap_inc, base]
  end
end

module N
  module M
    def self.append_features(base)
      ::N::M.extend(::CbWrap)
      res = super
      $log << [:super_val, res]
    end

    def tag = :outer
  end

  Target.include(M)
end
p [:wrap_shadow, Target.new.tag, $log.dup]
$log.clear

# 2. Foreign prepend_features and extend_object keep outer module paths.
class TargetP
  module MP
    def ptag = :inner_p
  end
end

module NP
  module MP
    def self.prepend_features(base)
      super
    end

    def ptag = :outer_p
  end

  TargetP.prepend(MP)
end
p [:wrap_prepend, TargetP.new.ptag]

class TargetE
  module ME
    def etag = :inner_e
  end
end

module NE
  module ME
    def self.extend_object(base)
      res = super
      $log << [:ext_super, res]
    end

    def etag = :outer_e
  end

  TargetE.extend(ME)
end
p [:wrap_extend, TargetE.etag, $log.dup]
$log.clear

# 3. Callbacks added inside append_features (before super, after super,
#    and without super), prepend_features, and extend_object run after
#    the feature hook body finishes.
module CbInc
  def included(base)
    $log << [:included, base]
  end
end

module MBefore
  def self.append_features(base)
    ::MBefore.extend(::CbInc)
    super
  end

  def tag = :before
end

class CBefore
  include MBefore
end
p [:before, CBefore.new.tag, $log.dup]
$log.clear

module MAfter
  def self.append_features(base)
    super
    ::MAfter.extend(::CbInc)
  end

  def tag = :after
end

class CAfter
  include MAfter
end
p [:after, CAfter.new.tag, $log.dup]
$log.clear

module MNoSuper
  def self.append_features(base)
    ::MNoSuper.extend(::CbInc)
  end

  def tag = :nosuper
end

class CNoSuper
  include MNoSuper
end
p [:nosuper, CNoSuper.new.respond_to?(:tag), $log.dup]
$log.clear

module CbPrep
  def prepended(base)
    $log << [:prepended, base]
  end
end

module MPrep
  def self.prepend_features(base)
    ::MPrep.extend(::CbPrep)
    super
  end

  def tag = :prep
end

class CPrep
  prepend MPrep
end
p [:prep, CPrep.new.tag, $log.dup]
$log.clear

module CbExt
  def extended(base)
    $log << [:extended, base]
  end
end

module MExt
  def self.extend_object(base)
    ::MExt.extend(::CbExt)
    super
  end

  def etag = :ext
end

class CExt
  extend MExt
end
p [:ext, CExt.etag, $log.dup]
$log.clear

# 4. Callback registered transitively through an extended hook run during
#    append_features fires after the transitive extend finishes.
module CbB
  def included(base)
    $log << [:baton_inc, base]
  end
end

module CbA
  def self.extended(mod)
    $log << [:baton_ext, mod]
    mod.extend(::CbB)
  end
end

module MBaton
  def self.append_features(base)
    super
    ::MBaton.extend(::CbA)
  end

  def btag = :baton
end

class CBaton
  include MBaton
end
p [:baton, CBaton.new.btag, $log.dup]
$log.clear

# 5. Replacing an existing included hook inside append_features invokes
#    the replacement callback.
module CbOld
  def included(base)
    $log << [:old_inc, base]
  end
end

module CbNew
  def included(base)
    $log << [:new_inc, base]
  end
end

module MOver
  extend CbOld

  def self.append_features(base)
    ::MOver.extend(::CbNew)
    super
  end

  def otag = :over
end

class COver
  include MOver
end
p [:override, COver.new.otag, $log.dup]
