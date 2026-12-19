require "date"

$VERBOSE = true
puts Date.jd(0, 0)
p Date.civil(2001, 2, 3, 3000000).start.to_i
p Date.new(2001, 2, 3).new_start(1).start.to_i
dt = DateTime.new(2001, 2, 3, 4, 5, 6, 0, Float::NAN)
p dt.start.to_i
p Date.strptime("2001-02-03", "%F", 1).start.to_i
dt = DateTime.strptime("2001-02-03", "%F", 1)
p dt.start.to_i
p Date.jd(0, 2298874).start.to_i
p Date.jd(0, 2426355).start.to_i
p Date.jd(0, Date::JULIAN).julian?
p Date.jd(0, Date::GREGORIAN).gregorian?
