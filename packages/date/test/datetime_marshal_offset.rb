require "date"

$VERBOSE = true
[1, Rational(1, 24), 5, -5].each do |offset|
  date = DateTime.allocate
  date.marshal_load([Rational(0), offset, Date::ITALY])
  p date.offset
  puts date.to_s
end
