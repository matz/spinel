# A Float fraction of a date or a time of day is to the nanosecond.
require "date"

def show(d) = puts(d.inspect)

d = DateTime.new(2001, 2, 3, 4, 5, 6.123456, "+03:00")
p d.sec_fraction, d.day_fraction, d.ajd
p d == DateTime.iso8601(d.iso8601(9))
p (d >> 1).sec_fraction, (d - 0.1).sec_fraction
show DateTime.new(2001, 2, 3.3)
show DateTime.new(2001, 2, 3, 4.51)
show DateTime.new(2001, 2, 3, 4, 5.7)
show DateTime.new(2001, 2, 3, 4, 5, 59.9999999999)
show DateTime.new(2001, 2, 3, 24.5)
show DateTime.new(2001, 2, 3, -1.5)
show DateTime.new(2001, 2, 3, 4, 5, -0.25)
show DateTime.new(2001, 2, 3, 4, 5, Rational(61, 7))
show DateTime.jd(2451944.123456789)
show DateTime.jd(2451944, 4, 5, 6.7)
show DateTime.ordinal(2001, 34.7)
show DateTime.commercial(2001, 5, 6.1)
show DateTime.new(2001, 2, 3) + 0.123456789
show DateTime.new(2001, 2, 3) + -2.3
show DateTime.new(2001, 2, 3) + 1e-15
p (Date.new(2001, 2, 3) + 0.1).ajd, (Date.new(2001, 2, 3) - 1.1).to_s
begin
  DateTime.new(2001, 2, 3, 4.5, 1)
rescue Date::Error => e
  p e.message
end
# a negative second or minute past one period is out of range
[[0, 0, -61], [0, 0, -60.5], [0, -61], [0, 0, -60], [0, 0, -0.5]].each do |time|
  puts DateTime.new(2001, 2, 3, *time).iso8601(1)
rescue Date::Error => e
  p e.message
end
show DateTime.jd(2451944.123456789)
p DateTime.jd(2460437.123456789).ajd, (DateTime.new(2024, 5, 6, 7, 8, 9.123456789) - DateTime.new(1601, 1, 1))
p DateTime.new(2024, 5, 6, 7, 8, 9.123456789, "+05:30").amjd, (Date.new(2024, 5, 6) + 123456.123456789).ajd
p DateTime.new(2001, 2, 3, 0, 0, Rational(1, 10**9)) <=> 2451943.5
