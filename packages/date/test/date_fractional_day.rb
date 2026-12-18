require "date"

Warning[:deprecated] = true
date = Date.jd(2451944.5)
p [date.jd, date.day_fraction]
p Date.jd(-0.5).day_fraction
p Date.new(2001, 2, 3.5).day_fraction
p Date.civil(2001, 2, 3.5).day_fraction
p Date.ordinal(2001, 34.5).day_fraction
p Date.commercial(2001, 5, Rational(3, 2)).day_fraction
date = Date.new(2001, 2, 3)
p (date + 0.5).day_fraction
p date.prev_day(0.5).day_fraction
p date.step(date + 1, 0.5).map(&:day_fraction)
p Date.jd(Rational(2451944)).day_fraction
p (date + 1.0).day_fraction
p (DateTime.new(2001, 2, 3) + 0.5).day_fraction
