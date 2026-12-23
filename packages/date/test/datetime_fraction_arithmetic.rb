# spinel: int64
require "date"

dt = DateTime.new(2002, 3, 14, 11, 22, 33, "-09:00")
extra = Rational(123456789, 1000000000) / 86400
puts (dt + extra).iso8601(9)
puts (dt - extra).iso8601(9)
midnight = DateTime.new(2002, 3, 14, 0, 0, 0, "+05:30")
puts (midnight - extra).iso8601(9)
edge = DateTime.new(2002, 3, 14, 23, 59, Rational(599, 10), "+05:30")
puts (edge + extra).iso8601(9)
puts (midnight + Rational(123456789, 100000000)).iso8601(6)
tiny = DateTime.jd(0, 0, 0, Rational(675, 2**47)) + Rational(-1, 2**54)
p [tiny.jd, tiny.hour, tiny.min, tiny.sec, tiny.sec_fraction]
big = DateTime.jd(-1, 0, 0, Rational(1, 2**39)) + Rational(9223372036854775807, 86400 * 2**40)
p [big.jd, big.hour, big.min, big.sec, big.sec_fraction]
