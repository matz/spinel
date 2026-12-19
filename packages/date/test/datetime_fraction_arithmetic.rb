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
