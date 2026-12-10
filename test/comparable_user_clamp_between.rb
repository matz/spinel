# User-defined clamp / between? methods and accessors on a class including
# Comparable must keep their own dispatch and return types instead of hitting
# Comparable's builtin shortcuts, while classes without overrides keep using
# Comparable's implementation.
class C
  include Comparable
  def clamp(a, b) = :custom_clamp
  def between?(a, b) = :custom_between
end

class CRange
  include Comparable
  def clamp(r) = :custom_range_clamp
end

class CWithCmp
  include Comparable
  def <=>(other) = 0
  def clamp(a, b) = :cmp_clamp
  def between?(a, b) = :cmp_between
end

class CAttr
  include Comparable
  attr_reader :clamp
  def initialize
    @clamp = :attr_clamp
  end
end

class BareComp
  include Comparable
end

p C.new.clamp(nil, nil)
p C.new.between?(nil, nil)
p CRange.new.clamp(1..2)
p CWithCmp.new.clamp(CWithCmp.new, CWithCmp.new)
p CWithCmp.new.between?(CWithCmp.new, CWithCmp.new)

ca = CAttr.new
p ca.clamp
p((ca.clamp(nil, nil) rescue $!.class))
p((ca.clamp(1..2) rescue $!.class))

b = BareComp.new
p b.clamp(nil, nil).equal?(b)

# undef_method :clamp / :between? must raise NoMethodError (even without <=>,
# and both at top level and inside methods), while undef_method :<=> alone must
# still allow Comparable#clamp(nil, nil).
class CUndefClamp
  include Comparable
  undef_method :clamp
  def run_clamp = clamp(nil, nil)
end

class CUndefBothWithCmp
  include Comparable
  def <=>(other) = 0
  undef_method :clamp
  undef_method :between?
  def run_clamp = clamp(nil, nil)
  def run_between(a, b) = between?(a, b)
end

class CUndefCmpOnly
  include Comparable
  undef_method :<=>
end

p((CUndefClamp.new.clamp(nil, nil) rescue $!.class))
p((CUndefClamp.new.run_clamp rescue $!.class))
u2 = CUndefBothWithCmp.new
p((u2.clamp(nil, nil) rescue $!.class))
p((u2.run_clamp rescue $!.class))
p((u2.between?(u2, u2) rescue $!.class))
p((u2.run_between(u2, u2) rescue $!.class))
ucmp = CUndefCmpOnly.new
p ucmp.clamp(nil, nil).equal?(ucmp)
p((ucmp.clamp(1, 2) rescue $!.class))

# Subclass overriding clamp / between? on a Comparable base class must run the
# subclass override when called through an inherited method on Base, while Base
# itself still uses Comparable's fallback.
class BaseComp
  include Comparable
  def run_clamp = self.clamp(nil, nil)
end

class SubComp < BaseComp
  def clamp(a, b) = :override
end

class BaseRangeComp
  include Comparable
  def run_range_clamp = self.clamp(1..2)
end

class SubRangeComp < BaseRangeComp
  def clamp(r) = :override_range
end

class BaseCmpSub
  include Comparable
  def <=>(other) = 0
  def run_clamp(a, b) = self.clamp(a, b)
  def run_between(a, b) = self.between?(a, b)
end

class SubCmpOverride < BaseCmpSub
  def clamp(a, b) = :sub_clamp
  def between?(a, b) = :sub_between
end

bc = BaseComp.new
p bc.run_clamp.equal?(bc)
p SubComp.new.run_clamp
p SubRangeComp.new.run_range_clamp

bcs = BaseCmpSub.new
p bcs.run_clamp(bcs, bcs).equal?(bcs)
p bcs.run_between(bcs, bcs)
scs = SubCmpOverride.new
p scs.run_clamp(bcs, bcs)
p scs.run_between(bcs, bcs)

# `super` in clamp / between? overrides reaches Comparable's own implementation
# (2-arg, range, splat, arity checks), while a class without Comparable raises.
class SuperComp
  include Comparable
  attr_reader :v
  def initialize(v) = @v = v
  def <=>(other)
    return @v <=> other.v if other.is_a?(SuperComp)
    return @v <=> other if other.is_a?(Integer)
    nil
  end
  def clamp(*a) = super
  def between?(a, b) = super
end

class SuperCompRange
  include Comparable
  attr_reader :v
  def initialize(v) = @v = v
  def <=>(other) = other.is_a?(SuperCompRange) ? @v <=> other.v : nil
  def clamp(r) = super
end

class SuperCompArity
  include Comparable
  def <=>(other) = 0
  def clamp = super
  def between?(a) = super
end

class SuperNoComp
  def clamp(a, b) = super
  def between?(a, b) = super
end

p SuperComp.new(5).clamp(SuperComp.new(1), SuperComp.new(3)).v
p SuperComp.new(5).clamp(1..3)
p SuperComp.new(2).between?(SuperComp.new(1), SuperComp.new(3))
p SuperComp.new(5).between?(SuperComp.new(1), SuperComp.new(3))
p SuperCompRange.new(5).clamp(SuperCompRange.new(1)..SuperCompRange.new(3)).v
p((SuperComp.new(5).clamp rescue $!.class))
p((SuperCompArity.new.clamp rescue $!.class))
p((SuperCompArity.new.between?(1) rescue $!.class))
p((SuperNoComp.new.clamp(1, 2) rescue $!.class))
p((SuperNoComp.new.between?(1, 2) rescue $!.class))

# Ancestor undef of clamp / between? must still raise NoMethodError on super
class AncCompBase
  include Comparable
  def <=>(other) = 0
end
class AncCompUndef < AncCompBase
  undef clamp
  undef between?
end
class AncCompSub < AncCompUndef
  def clamp(a, b) = super
  def between?(a, b) = super
end
p((AncCompSub.new.clamp(nil, nil) rescue $!.class))
p((AncCompSub.new.between?(1, 3) rescue $!.class))

# Captured parameter reassigned before bare super must forward the updated cell
class SuperCapturedParam
  include Comparable
  attr_reader :v
  def initialize(v) = @v = v
  def <=>(other) = @v <=> other
  def between?(a, b)
    pr = proc { a }
    a = 6
    pr.call
    super
  end
  def clamp(a, b)
    pr = proc { a }
    a = 6
    pr.call
    super
  end
end
p SuperCapturedParam.new(5).between?(1, 9)
p SuperCapturedParam.new(5).clamp(1, 9)

# undef_method :<=> on Comparable super must raise NoMethodError while keeping
# clamp(nil, nil) / clamp(nil..nil) and bounds-order ArgumentError.
class SuperUndefCmp
  include Comparable
  undef_method :<=>
  def clamp(a, b) = super
  def between?(a, b) = super
end
class SuperUndefCmpRange
  include Comparable
  undef_method :<=>
  def clamp(r) = super
end
uc_s = SuperUndefCmp.new
p uc_s.clamp(nil, nil).equal?(uc_s)
p((uc_s.clamp(3, 1) rescue $!.class))
p((uc_s.clamp(1, 3) rescue $!.class))
p((uc_s.between?(1, 3) rescue $!.class))
uc_r = SuperUndefCmpRange.new
p uc_r.clamp(nil..nil).equal?(uc_r)
p((uc_r.clamp(3..1) rescue $!.class))
p((uc_r.clamp(1..3) rescue $!.class))

# Comparable included in C precedes B's undef in C's ancestors
class CompIncA
  alias clamp itself
end
class CompIncB < CompIncA
  undef clamp
end
class CompIncC < CompIncB
  include Comparable
  def clamp(a, b) = super
end
cic = CompIncC.new
p cic.clamp(nil, nil).equal?(cic)

# BasicObject subclass with Comparable and no <=> must raise NoMethodError
# (while one including Kernel inherits Kernel#<=>).
class BlankComp < BasicObject
  include ::Comparable
  def between?(a, b) = super
  def clamp(a, b) = super
end
class BlankCompKern < BasicObject
  include ::Kernel
  include ::Comparable
  def between?(a, b) = super
end
bc_blank = BlankComp.new
p((bc_blank.between?(bc_blank, bc_blank) rescue $!.class))
p bc_blank.clamp(nil, nil).equal?(bc_blank)
p((bc_blank.clamp(1, 3) rescue $!.class))
bc_kern = BlankCompKern.new
p bc_kern.between?(bc_kern, bc_kern)
