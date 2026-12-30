# Verify constant lookup order and rooted constant paths after unifying
# nt_const_path_text() and routing const_defined_slot/const_seen_by_class
# through cpv_order_in() / const_lookup_order_in().
module DeepBase
  DEEP_C = :deep_base
end

module DeepMid
  include DeepBase
end

module Dia1
  DIA = :dia1 if false
end

module Dia2
  include Dia1
end

module Dia3
  DIA = :dia3
end

module PrepMod
  SHARED = :from_prep
  ANC_ONLY = :from_prep_anc
end

class Object
  prepend PrepMod
  include DeepMid
  include Dia1
  include Dia3
  include Dia2
  SHARED = :from_object
  ANC_ONLY = :from_object_cond if false
end

module BasicMixin
  BO_MIX = :bo_mix
end

class BasicObject
  include ::BasicMixin
  BO_OWN = :bo_own
end

class Blank < BasicObject
end

module Outer
  module ::TopM
    def tag
      :top_m
    end
  end

  module ::TopM2
    def tag2
      :top_m2
    end
  end

  module TopM
    def tag
      :outer_top_m
    end
  end

  class UseRooted
    include ::TopM, ::TopM2
  end

  class UseInner
    include TopM
  end
end

class Holder
end

p Object.const_defined?(:SHARED)
p Object::SHARED
p Holder.const_defined?(:ANC_ONLY)
p Object.const_defined?(:DIA)
p Holder.const_defined?(:DEEP_C)
p Holder::DEEP_C
p Holder.const_defined?(:BO_OWN)
p Holder.const_defined?(:BO_MIX)
p Blank.const_defined?(:BO_OWN)
p Blank.const_defined?(:BO_MIX)
p Blank::BO_OWN
p Blank::BO_MIX
p Outer::UseRooted.new.tag
p Outer::UseRooted.new.tag2
p Outer::UseInner.new.tag
