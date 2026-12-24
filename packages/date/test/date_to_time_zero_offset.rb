# DateTime#to_time of a zero offset is a +0000 time, not a UTC one.
require "date"

[DateTime.new(2001, 2, 3, 12), DateTime.new(2001, 2, 3, 4, 5, 6.5r, "+0"),
 DateTime.new(2001, 2, 3, 4, 5, 6, "+7"), DateTime.parse("2001-02-03T04:05:06Z")].each do |x|
  t = x.to_time
  p t, t.utc?, t.utc_offset, t.zone, t.subsec
  p t.to_datetime == x, t.strftime("%z")
end
