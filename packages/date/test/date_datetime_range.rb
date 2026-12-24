# A Range from a DateTime to one a sum gives.
require "date"

d = DateTime.new(2001, 2, 3, 4)
puts (d..d + 2).map(&:to_s)
p (d..d + 2).include?(d + 1), (d...d + 2).cover?(d + 2)
puts (d..d + 4).step(2).map(&:to_s)
puts (Date.new(2001, 2, 3)..DateTime.new(2001, 2, 5)).map(&:to_s)
