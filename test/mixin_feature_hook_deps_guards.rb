# Guards, dependency recording, and prepend_features for concern feature hooks.

# 1. Ancestry guard after super stays dynamic and sees post-mixin ancestry.
module PostSuper
  def self.append_features(base)
    super
    puts "after" unless base < self
    puts "included" if base < self
  end
  def post_hi = :post_hi
end
class PostSuperC
  include PostSuper
end
p PostSuperC.include?(PostSuper), PostSuperC.new.post_hi

# 2. Repeating mixin site keeps `base < self` dynamic across iterations.
module RepMod
  @n = 0
  def self.append_features(base)
    return false if base < self
    @n += 1
    super
  end
  def self.n = @n
end
class RepC
  2.times do
    include RepMod
  end
end
p RepC.include?(RepMod), RepMod.n

# 3. Unrecorded mutation of @_dependencies declines dependency replay for that
# concern while unaffected concerns still splice.
module MutConcern
  def self.extended(base)
    base.instance_variable_set(:@_mut_deps, [])
  end
  def append_features(base)
    if base.instance_variable_defined?(:@_mut_deps)
      base.instance_variable_get(:@_mut_deps) << self
      false
    else
      return false if base < self
      @_mut_deps.each { |dep| base.include(dep) }
      super
      base.extend const_get(:ClassMethods) if const_defined?(:ClassMethods)
    end
  end
end
module MutBase
  extend MutConcern
  module ClassMethods
    def mut_base_cm = :mut_base_cm
  end
end
module MutExtra
  extend MutConcern
  module ClassMethods
    def mut_extra_cm = :mut_extra_cm
  end
end
module MutMid
  extend MutConcern
  include MutBase
  self.instance_variable_get(:@_mut_deps) << MutExtra
  module ClassMethods
    def mut_mid_cm = :mut_mid_cm
  end
end
module MutSelfDef
  extend MutConcern
  include MutBase
  def self.add_extra
    @_mut_deps << MutExtra
  end
  add_extra
  module ClassMethods
    def mut_self_cm = :mut_self_cm
  end
end
module MutSclassDef
  extend MutConcern
  include MutBase
  class << self
    def add_extra
      @_mut_deps << MutExtra
    end
  end
  add_extra
  module ClassMethods
    def mut_sclass_cm = :mut_sclass_cm
  end
end
module MutClean
  extend MutConcern
  include MutBase
  module ClassMethods
    def mut_clean_cm = :mut_clean_cm
  end
end
class MutB
  include MutMid
end
class MutSelfC
  include MutSelfDef
end
class MutSclassC
  include MutSclassDef
end
class MutC
  include MutClean
end
p MutMid.instance_variable_get(:@_mut_deps)
p MutSelfDef.instance_variable_get(:@_mut_deps)
p MutSclassDef.instance_variable_get(:@_mut_deps)
p MutB.respond_to?(:mut_base_cm) == MutB.respond_to?(:mut_extra_cm)
p MutSelfC.respond_to?(:mut_base_cm) == MutSelfC.respond_to?(:mut_extra_cm)
p MutSclassC.respond_to?(:mut_base_cm) == MutSclassC.respond_to?(:mut_extra_cm)
p MutC.mut_clean_cm, MutC.mut_base_cm

# 4. Append removed by an earlier unconditional return is not recorded.
module DeadConcern
  def self.extended(base)
    base.instance_variable_set(:@_dead_deps, [])
  end
  def append_features(base)
    if base.instance_variable_defined?(:@_dead_deps)
      return false
      base.instance_variable_get(:@_dead_deps) << self
    else
      return false if base < self
      @_dead_deps.each { |dep| base.include(dep) }
      super
      base.extend const_get(:ClassMethods) if const_defined?(:ClassMethods)
    end
  end
end
module DeadBase
  extend DeadConcern
  module ClassMethods
    def dead_base_cm = :dead_base_cm
  end
end
module DeadMid
  extend DeadConcern
  include DeadBase
  module ClassMethods
    def dead_mid_cm = :dead_mid_cm
  end
end
class DeadB
  include DeadMid
end
p DeadMid.instance_variable_get(:@_dead_deps)
p DeadB.include?(DeadBase), DeadB.include?(DeadMid), DeadB.dead_mid_cm, DeadB.respond_to?(:dead_base_cm)

# 5. Append behind a runtime `return if` is not recorded as unconditional.
$dep_skip = true
module CondConcern
  def self.extended(base)
    base.instance_variable_set(:@_cond_deps, [])
  end
  def append_features(base)
    if base.instance_variable_defined?(:@_cond_deps)
      return false if $dep_skip
      base.instance_variable_get(:@_cond_deps) << self
      false
    else
      return false if base < self
      @_cond_deps.each { |dep| base.include(dep) }
      super
      base.extend const_get(:ClassMethods) if const_defined?(:ClassMethods)
    end
  end
end
module CondBase
  extend CondConcern
  module ClassMethods
    def cond_base_cm = :cond_base_cm
  end
end
module CondMid
  extend CondConcern
  include CondBase
  module ClassMethods
    def cond_mid_cm = :cond_mid_cm
  end
end
class CondB
  include CondMid
end
p CondMid.instance_variable_get(:@_cond_deps)
p CondB.include?(CondBase), CondB.include?(CondMid), CondB.respond_to?(:cond_base_cm)

# 6. Append whose splice exceeds the 64-copy return-elimination budget is not published.
$budget_f = false
module BudgetConcern
  def self.extended(base)
    base.instance_variable_set(:@_budget_deps, [])
  end
  def append_features(base)
    if base.instance_variable_defined?(:@_budget_deps)
      base.instance_variable_get(:@_budget_deps) << self
      return false if $budget_f
      return false if $budget_f
      return false if $budget_f
      return false if $budget_f
      return false if $budget_f
      return false if $budget_f
      return false if $budget_f
      return false if $budget_f
      return false if $budget_f
      return false if $budget_f
      return false if $budget_f
      return false if $budget_f
      return false if $budget_f
      return false if $budget_f
      return false if $budget_f
      return false if $budget_f
      return false if $budget_f
      return false if $budget_f
      return false if $budget_f
      return false if $budget_f
      return false if $budget_f
      return false if $budget_f
      return false if $budget_f
      return false if $budget_f
      return false if $budget_f
      return false if $budget_f
      return false if $budget_f
      return false if $budget_f
      return false if $budget_f
      return false if $budget_f
      return false if $budget_f
      return false if $budget_f
      return false if $budget_f
      false
    else
      return false if base < self
      @_budget_deps.each { |dep| base.include(dep) }
      super
      base.extend const_get(:ClassMethods) if const_defined?(:ClassMethods)
    end
  end
end
module BudgetBase
  extend BudgetConcern
  module ClassMethods
    def budget_base_cm = :budget_base_cm
  end
end
module BudgetMid
  extend BudgetConcern
  include BudgetBase
  module ClassMethods
    def budget_mid_cm = :budget_mid_cm
  end
end
class BudgetB
  include BudgetMid
end
p BudgetMid.instance_variable_get(:@_budget_deps).include?(BudgetBase) == BudgetB.respond_to?(:budget_base_cm)

# 7. Uninitialized dependency ivar declines loop expansion.
module UninitMod
  def self.append_features(base)
    @uninit_deps.each { |dep| base.include(dep) }
    super
    base.extend const_get(:CM) if const_defined?(:CM)
  end
  module CM
    def uninit_cm = :uninit_cm
  end
end
class UninitC
  begin
    include UninitMod
  rescue NoMethodError
  end
end
p UninitC.respond_to?(:uninit_cm)

# 8. prepend_features with unshift dependencies, ClassMethods, and prepended do.
module PrepConcern
  def self.extended(base)
    base.instance_variable_set(:@_prep_deps, [])
  end
  def prepend_features(base)
    if base.instance_variable_defined?(:@_prep_deps)
      base.instance_variable_get(:@_prep_deps).unshift(self)
      false
    else
      return false if base < self
      @_prep_deps.each { |dep| base.prepend(dep) }
      super
      base.extend const_get(:ClassMethods) if const_defined?(:ClassMethods)
      base.class_eval(&@_prepended_block) if instance_variable_defined?(:@_prepended_block)
    end
  end
  def prepended(base = nil, &block)
    if base.nil?
      if instance_variable_defined?(:@_prepended_block)
        raise "dup"
      else
        @_prepended_block = block
      end
    else
      super
    end
  end
end
module PrepDep
  extend PrepConcern
  prepended do
    def from_prep_dep = :from_prep_dep
  end
  def tag = :dep
end
module PrepOuter
  extend PrepConcern
  prepend PrepDep
  module ClassMethods
    def prep_cm = :prep_cm
  end
  prepended do
    def from_prep_outer = :from_prep_outer
  end
  def tag = :outer
end
class PrepA
  prepend PrepOuter
  def tag = :a
end
p PrepA.ancestors.take(3), PrepA.prep_cm, PrepA.new.from_prep_dep, PrepA.new.from_prep_outer, PrepA.new.tag
