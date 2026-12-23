require "date"

p Date._parse("2001-02-03T04:05:06+24:00").values_at(:zone, :offset)
p Date._parse("2001-02-03T04:05:06+23:60").values_at(:zone, :offset)
p Date._parse("2001-02-03T04:05:06+1260").values_at(:zone, :offset)
p Date._parse("2001-02-03T04:05:06+125960").values_at(:zone, :offset)
p Date._parse("2001-02-03T04:05:06+12345").values_at(:zone, :offset)
p Date._strptime("2001-02-03T04:05:06+1260", "%FT%T%z").values_at(:zone, :offset)
dt = DateTime.parse("2001-02-03T04:05:06+1260")
p dt.offset
p Date._strptime("+00,123", "%z")[:offset]
p DateTime.civil(2001, 2, 3, 0, 0, 0, "+00.123").offset
p DateTime.civil(2001, 2, 3, 0, 0, 0, "+00.5").offset
p DateTime.civil(2001, 2, 3, 0, 0, 0, "+01.0").offset
p DateTime.civil(2001, 2, 3, 0, 0, 0, "+2400").offset
p DateTime.civil(2001, 2, 3, 0, 0, 0, "+2500").offset
