# The long chain exhausts the bounded lookup order. Both its own constants
# and those of an unrelated direct mixin remain visible.

module Holder; X = 1; end
module M0; Y = 2; end
module M1; include M0; end
module M2; include M1; end
module M3; include M2; end
module M4; include M3; end
module M5; include M4; end
module M6; include M5; end
module M7; include M6; end
module M8; include M7; end
module M9; include M8; end
module M10; include M9; end
module M11; include M10; end
module M12; include M11; end
module M13; include M12; end
module M14; include M13; end
module M15; include M14; end
module M16; include M15; end
module M17; include M16; end
module M18; include M17; end
class C
  include Holder
  include M18
end
p C.const_defined?(:X)
p C.const_defined?(:Y)
p C.const_defined?(:X, false)
p C.const_defined?(:Z)

p C.const_defined?(:LATER)
module Holder
  LATER = 3
end
p C.const_defined?(:LATER)

module BaseMixin
end
class BasicObject
  include ::BaseMixin
end
class Blank < BasicObject
  include ::M18
end
class ShortBlank < BasicObject
end

# Only qualified reads observe PATH_ONLY before its assignment.
p Object.const_defined?("Blank::PATH_ONLY")
p Object.const_defined?("ShortBlank::PATH_ONLY")
p Object.const_defined?("Blank::MIX_LATER")
p Object.const_defined?("ShortBlank::MIX_LATER")
p Blank.const_defined?(:BASE_LATER)
p Blank.const_defined?(:MIX_LATER)
p ShortBlank.const_defined?(:BASE_LATER)
class BasicObject
  BASE_LATER = 4
  PATH_ONLY = 7
end
module BaseMixin
  MIX_LATER = 5
end
p Blank.const_defined?(:BASE_LATER)
p Blank.const_defined?(:MIX_LATER)
p ShortBlank.const_defined?(:BASE_LATER)
p Object.const_defined?("Blank::PATH_ONLY")
p Object.const_defined?("ShortBlank::PATH_ONLY")
p Object.const_defined?("Blank::MIX_LATER")
p Object.const_defined?("ShortBlank::MIX_LATER")
p Object.const_defined?("Blank::BASE_LATER", false)
p Object.const_defined?("ShortBlank::BASE_LATER", false)
TOP_ONLY = 6
p Object.const_defined?("Blank::TOP_ONLY")
p Object.const_defined?("ShortBlank::TOP_ONLY")

# An ordinary class can reach past Object, but a write on Object hides
# that fallback. Both the bounded and exhausted walks follow this rule.
class Short; end
p Object.const_defined?("C::BASE")
p Object.const_defined?("Short::BASE")
class BasicObject
  BASE = 8
end
p Object.const_defined?("C::BASE")
p Object.const_defined?("Short::BASE")
p Object.const_defined?("Holder::BASE")
p Object.const_defined?("C::BASE", false)
p Object.const_defined?("C::TOP_ONLY")
p Object.const_defined?("Short::TOP_ONLY")
class Object
  BASE = 9
end
p Object.const_defined?("C::BASE")
p Object.const_defined?("Short::BASE")
module Holder
  BASE = 10
end
p Object.const_defined?("C::BASE")

# A header can shadow an inherited value, and a qualified header can
# define a member without a separate reopening of its owner.
class BasicObject
  Token = 11
end
p Object.const_defined?("C::Token")
class Token; end
p Object.const_defined?("C::Token")
p Object.const_defined?("C::Marker")
class Kernel::Marker; end
p Object.const_defined?("C::Marker")
