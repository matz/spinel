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
Date.parse("2001-02-03", true, 5)
DateTime.parse("2001-02-03", true, 5)
DateTime.civil(2001, 2, 3, 4, 5, 6, 0, 5)
p DateTime.now(5).start
Date.new(2001, 2, 3, 5)
Date.rfc822("Sat, 3 Feb 2001 00:00:00 +0000", 5)
DateTime.rfc822("Sat, 3 Feb 2001 00:00:00 +0000", 5)
p Date.valid_civil?(1500, 2, 29, 5)
p Date.valid_date?(1500, 2, 29, 5)
p Date.valid_ordinal?(1500, 366, 5)
p Date.valid_commercial?(2001, 5, 3, 5)
p Date.valid_jd?(2451944, 5)
p Date.valid_civil?(1500, 2, 29)
p Date.valid_civil?(1582, 10, 10, 5)
p Date.valid_civil?(1582, 10, 4, 5)
p Date.valid_civil?(1582, 10, 15, 5)
p Date.valid_ordinal?(1582, 365, 5)
p Date.valid_ordinal?(1582, 356, 5)
p Date.valid_commercial?(1582, 41, 1, 5)
p Date.valid_commercial?(1582, 52, 7, 5)
p Date.valid_commercial?(1582, 53, 1, 5)
p Date.valid_civil?(1900, 2, 29, 5)
d = DateTime.now(3_000_000).to_date
dt = d.to_datetime
p [d.start, dt.start, dt.jd == d.jd, dt.to_date.jd == d.jd]
g = Date.new(2001, 2, 3, Date::GREGORIAN)
p [g.to_datetime.start, g.to_datetime.jd == g.jd, g.to_datetime.to_s]
p Date.new(2001, 2, 3).to_datetime
