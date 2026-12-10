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
