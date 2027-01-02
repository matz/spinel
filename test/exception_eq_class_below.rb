# spinel: share
# Two exceptions of a known class are compared by the `==` of a class below where
# the receiver is of that class, and by Exception's until the class itself gets one.

class Low < StandardError
  def me = self
end
class Lower < Low
  def ==(o) = o.message == "z"
end
class Lowest < Low; end
low = Low.new("a").me
p low == Low.new("a"), low == Low.new("b"), low == low
lower = Lower.new("a").me
p lower == Low.new("z"), lower == Low.new("a"), lower == lower
p lower != Low.new("z"), lower != Low.new("a"), lower === Low.new("z")
puts(if lower == Low.new("z") then "yes" else "no" end)
lowest = Lowest.new("a").me
p lowest == Lowest.new("a"), lowest == Low.new("a"), lowest != lowest

class Late < StandardError; end
class BelowLate < Late; end
late = Late.new("a")
p late == late, late == Late.new("a"), late == Late.new("b"), late == 1, late != late
def none(made)
  late = made ? Late.new("a") : nil
  p late == nil, late != nil
end
none(true)
none(false)
class Late
  def ==(o) = super || o == 1
end
p late == late, late == Late.new("a"), late == Late.new("b"), late == 1, late != late

class Tagged < StandardError; end
class BelowTagged < Tagged; end
tagged = Tagged.new("a")
p tagged == tagged, tagged == Tagged.new("b")
class Tagged
  def ==(o) = o.message == "b" ? :b : nil
end
p tagged == tagged, tagged == Tagged.new("b")
