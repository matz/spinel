require "date"

source = Date.jd(2451944)
date = source.clone(freeze: true)
p date.frozen?
p [date.year, date.mon, date.mday]
puts date.to_s
p source.frozen?
p source.clone(freeze: false).year

dt = DateTime.jd(2451944, 4, 5, Rational(13, 2), "+02:00")
copy = dt.clone(freeze: true)
p copy.frozen?
puts copy.iso8601(3)
