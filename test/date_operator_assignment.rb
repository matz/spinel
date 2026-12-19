require "date"

date = DateTime.new(2001, 2, 3, 4, 5, 6, "+01:00")
date -= 1
puts date
date += Rational(1, 2)
puts date

elapsed = DateTime.new(2001, 2, 3, 4, 5, 6, "+01:00")
elapsed -= DateTime.new(2001, 2, 2, 4, 5, 6, "+01:00")
p elapsed
