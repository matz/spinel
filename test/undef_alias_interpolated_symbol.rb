# Constant-foldable interpolated symbol names in undef and alias.
class R
  PREFIX = "ab"
  def abcd = 1
  def keep = 2
  def efgh = 3
  def m3 = 4
  def x = 5
  def y = 6

  undef :"ab#{"cd"}"
  undef :"#{:efgh}"
  undef :"m#{1 + 2}"
  undef :"#{"x"}", :"#{:y}"

  def abxy = 7
  undef :"#{PREFIX}xy"

  loc = :gone
  def gone = 8
  undef :"#{loc}"

  alias :"al#{"ias1"}" :"ke#{"ep"}"
  alias :"#{:alias2}" :keep
  alias :alias3 :"#{:keep}"
end

r = R.new
p r.keep, r.alias1, r.alias2, r.alias3
%i[abcd efgh m3 x y abxy gone].each do |m|
  begin
    r.public_send(m)
    p [m, :called]
  rescue NoMethodError
    p [m, :undef]
  end
end

class Base
  def inherited_m = :base
end

class Sub < Base
  undef :"inherited_#{"m"}"
end

begin
  Sub.new.inherited_m
  p :called
rescue NoMethodError
  p :sub_undef
end

class Missing
  undef :"no_such_#{"method"}"
rescue NameError => e
  p [e.class, e.name]
end

module OuterScope
  OUTER_PFX = "outer"
  OUTER_VAL = OUTER_PFX
  class Inner
    OUTER_PFX = "inner"
    def outer_m = 1
    def inner_m = 2
    undef :"#{OUTER_VAL}_m"
    undef :"#{OUTER_PFX}_m"
  end
end

oi = OuterScope::Inner.new
%i[outer_m inner_m].each do |m|
  begin
    oi.public_send(m)
    p [m, :called]
  rescue NoMethodError
    p [m, :undef]
  end
end

class OwnConstBeatsMixin
  include Math
  E = "own"
  def own = 1
  undef :"#{E}"
end

begin
  OwnConstBeatsMixin.new.own
  p :called
rescue NoMethodError
  p :own_undef
end
