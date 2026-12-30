# The operators of Comparable of Time ask a <=> that the program wrote, as
# ActiveSupport does for its TimeWithZone.
class W
  include Comparable
  def initialize(t); @t=t; end
  def to_t; @t; end
  def <=>(o); @t<=>(W === o ? o.to_t : o); end
end
class Time
  def cmp2(o); W === o ? cmp1(o.to_t) : cmp1(o); end
  alias_method :cmp1, :<=>
  alias_method :<=>, :cmp2
end
t=Time.at(5); w=W.new(Time.at(6))
p t<=>w
p t<w, t<=w, t>w, t>=w, t==w
p t.between?(w,w), t.clamp(t,t)==t
p t.between?(t,w)
p w>t
p [w,t].min.equal?(t), [w,t].sort.first.equal?(t)
begin; t < 3; rescue => e; p e.class, e.message; end
# between? and clamp go by <=> alone, stop at the lower bound, and take a
# <=> that answers a Float; the same object is == with no call
class Time
  def <(o); false; end
  def cmp3(o)
    raise "upper asked" if W === o ? false : (to_i == 0 && o.to_i == 2)
    $nil_cmp ? nil : cmp2(o)&.to_f
  end
  alias_method :<=>, :cmp3
end
a, lo, hi = Time.at(0), Time.at(1), Time.at(2)
p a.between?(lo, hi), a.clamp(lo, hi) == lo, lo.between?(a, hi), hi.clamp(a, lo) == lo, lo.clamp(lo, hi).equal?(lo)
p lo <= hi, hi > lo, lo >= hi, lo == Time.at(1), lo != Time.at(1), lo == hi
begin; lo.clamp(hi, lo); rescue ArgumentError => e; puts e.message; end
$nil_cmp = true
p lo == lo, lo != lo, lo == Time.at(1)
begin; lo > hi; rescue ArgumentError => e; puts e.message; end
begin
  [lo, hi].min
rescue ArgumentError => e
  p e.class
end
class Time
  def <=>(other) = other.to_i <=> to_i
end
p [lo, hi].min.to_i, [lo, hi].max.to_i, [lo, hi].sort.map(&:to_i)
