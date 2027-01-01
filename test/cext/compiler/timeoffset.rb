require_relative "timeoffset"

p TimeOffset.offset(Time.utc(2020))
p TimeOffset.offset(Time.new(2020, 1, 1, 0, 0, 0, "+05:45"))
p TimeOffset.offset(Time.new(2020, 1, 1, 0, 0, 0, "-03:30"))
