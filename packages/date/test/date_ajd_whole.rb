# ajd is an Integer where it is whole; amjd and a difference stay Rational.
require "date"

d = Date.new(2001, 2, 3)
noon = DateTime.new(2001, 2, 3, 12)
[d, noon, DateTime.new(2001, 2, 3), DateTime.new(2001, 2, 3, 0, 0, 0, "+12"),
 DateTime.new(2001, 2, 3, 4, 5, 6, "+7"), d + 0.5r, d + 0.25r, DateTime.new(2001, 2, 3, 12, 0, 0.5r)].each do |x|
  p [x.ajd, x.ajd.class, x.amjd, x - d, x - noon, d - x]
  p [x <=> 2451944, x == 2451944, x <=> 2451943.5, x <=> x.ajd]
end
