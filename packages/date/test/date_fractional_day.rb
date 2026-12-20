require "date"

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
quarter = Date.jd(2451944.25)
p quarter.inspect
p (quarter >> 1).day_fraction
p (quarter << 1).day_fraction
p quarter.next_month.day_fraction
p quarter.new_start(quarter.start) - quarter
p quarter.gregorian.day_fraction
p quarter.julian.day_fraction
p quarter.upto(quarter + 2).map(&:day_fraction)
p quarter.step(quarter + 4, 2).map(&:day_fraction)
p (quarter + 2).downto(quarter).map(&:day_fraction)
p Date.new(2001, 2, 12).downto(Date.jd(2451940.5)).map(&:to_s)
p Date.civil(2001, 2, 3.1).day_fraction
p Date.jd(2451944.1).day_fraction
p Date.jd(-0.1).day_fraction
p Date.jd(2451944.123456789).inspect
p Date.civil(2001, 2, 3.333333333).day_fraction
p Date.new(2001, 1, 3.9999999999999996).to_s
p Date.civil(2001, 1, 3.9999999999999996).to_s
p Date.civil(2001, 1, 31.999999999999996).to_s
p Date.commercial(2001, 1, 7.999999999999999).to_s
p Date.jd(Rational(1, 7)).inspect
p Date.jd(8.79793032171687).day_fraction
p Date.jd(2451944.7).day_fraction
p Date.jd(0.5 / 86400e9).day_fraction
p Date.jd(2825307.5039163986).day_fraction
