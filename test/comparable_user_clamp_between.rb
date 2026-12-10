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
