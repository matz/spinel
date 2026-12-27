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
show DateTime.jd(2451944.12345)
show DateTime.jd(2451944.125)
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
# a large number of days with a fraction to the nanosecond
p DateTime.jd(2460437.123456789).ajd.to_f.round(3)
p((Date.new(2024, 5, 6) - 123456.1).to_s)
p Date.jd(2460437) + 123456.1 > Date.jd(2460437)
p(((Date.new(1582, 10, 4) + 123456.1) >> 3).to_s)
p ((Date.jd(0) + 2460437.123456789) - Date.jd(0)).to_f.round(6)
p (DateTime.new(2024, 5, 6, 7, 8, 9) + -123456.123456789).iso8601(9)
# a Rational fraction is exact
t = DateTime.new(2001, 2, 3, 0, 0, Rational(1, 10**15))
p t.sec_fraction, t.iso8601(15), t <=> Date.new(2001, 2, 3), DateTime.jd(2451944, 0, 0, Rational(1, 10**15)) == t
p DateTime.ordinal(2001, 34, 0, 0, Rational(1, 10**15)) == t, DateTime.commercial(2001, 5, 6, 0, 0, Rational(1, 10**15)) == t
p (Date.jd(0) + -1e6).jd, (Date.jd(0) + -1.75).jd
# a Float added to or taken from a date that a Float gave, and the days between two of them
x = DateTime.jd(54543.015436339)
y = DateTime.jd(2460000.0750019932)
puts((x + 0.640410790798625).iso8601(9), (DateTime.jd(38421.614934665) + 0.03148595068586668).iso8601(9))
puts((y - 0.14).iso8601(9), (y + 0.35 - 0.7071067811).iso8601(9), (Date.new(2024, 1, 1) + 5000000.707106781 - 1.7071067811).to_s)
puts((Date.new(1582, 10, 4) - 100.123456789 - 123456.789).to_s, y.sec_fraction, (y - 0.14).sec_fraction)
p y - DateTime.new(2024, 5, 6, 7.123456789), DateTime.new(2024, 5, 6, 7, 8, 9.123456789) - y, y - Date.new(2024, 5, 6)
p((x - y).to_f.round(6), (y - x).to_f.round(6), (y + 0.3).ajd.to_f.round(6), (y - 0.3).amjd.to_f.round(6))
p y.new_offset("+09:00") - y, y.new_start(Date::JULIAN) - y, y.dup == y, (y + 1) - y, (y >> 1).iso8601(9)
p DateTime.jd(2460000) + 0.71875 - (DateTime.jd(2460000) + Rational(1, 7)), y + Rational(1, 7) - y
[Float::INFINITY, -Float::INFINITY, Float::NAN].each do |f|
  Date.new(2024, 1, 1) - f
rescue FloatDomainError => e
  p e.message
end
begin
  DateTime.new(2001, 2, 3, 4, -1e18)
rescue RangeError => e
  p e.message
end
p DateTime.new(2024, 5, 7.0).hash == DateTime.new(2024, 5, 6 + 2.5e-6).hash, DateTime.new(2024, 5, 7.0).hash == DateTime.new(2024, 5, 7).hash
# the day of DateTime.new, the amjd of a Date, and a copy that Marshal makes
a = DateTime.new(2024, 5, 6 + 4000.1 % 9)
p a.ajd.to_f.round(4), (a - DateTime.new(2024, 1, 1)).to_f.round(5)
p (Date.new(-4712, 1, 1) + 4000.123456789).amjd.to_f.round(3)
[DateTime.jd(2460437.3), Date.new(2024, 5, 6) + 0.123456789, DateTime.new(2024, 5, 6, 7, 8, 9.123456789, "+09:00")].each do |d|
  m = Marshal.load(Marshal.dump(Marshal.load(Marshal.dump(d))))
  p m == d, m.ajd.to_f.round(3), m.amjd.to_f.round(3), (m - DateTime.new(2024, 1, 1)).to_f.round(5)
  p m.new_start(Date::JULIAN).ajd == d.ajd, (m >> 1).ajd.to_f.round(3)
end
p Marshal.dump(DateTime.jd(2460437.5)) == Marshal.dump(DateTime.new(2024, 5, 6, 12))
