require "date"

local = DateTime.new(2001, 2, 4, 0, 30, Rational(1, 2), "+01:00")
utc = DateTime.new(2001, 2, 3, 23, 30, Rational(1, 2))
p local <=> utc
p local == utc
p local.eql?(utc)
p local === utc
p local <=> DateTime.new(2001, 2, 3, 23, 30)
p Date.new(2001, 2, 3).eql?(DateTime.new(2001, 2, 2, 19, 0, 0, "-05:00"))
p Date.new(2001, 2, 3).eql?(Date.new(2001, 2, 3).ajd)

class DateComparisonNumber < Numeric
  def coerce(other)
    [self, other]
  end

  def <=>(other)
    5
  end
end

p Date.new(2001, 2, 3) <=> DateComparisonNumber.new

date = Date.new(2001, 2, 3)
p date.hash == date.new_start(Date::GREGORIAN).hash
p local.hash == utc.hash
p date.hash == DateTime.new(2001, 2, 3).hash
p({ date => "midnight" }[DateTime.new(2001, 2, 2, 19, 0, 0, "-05:00")])
