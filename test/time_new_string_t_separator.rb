# Time.new(String) reads an ISO 8601 `T` between the date and the time, as
# CRuby 3.3 and later do: Active Model's time types call it first and take
# their Date._parse fallback only on ArgumentError
["2001-02-03T04:05:06", "2001-02-03 04:05:06", "2001-02-03T04:05:06Z",
 "2001-02-03T04:05:06.5Z", "2001-02-03T04:05:06.123456789+09:00",
 "2001-02-03T04:05:06+09:00", "2001-02-03T04:05:06 -05:30"].each do |s|
  t = Time.new(s, in: "UTC")
  p [t.year, t.month, t.day, t.hour, t.min, t.sec, t.nsec, t.utc_offset]
end

# each field is two digits, with no blank in it, after one blank or one T
["2001-02-03TT04:05:06", "2001-02-03T 04:05:06", "2001-02-03_04:05:06",
 "2001-02-03T4:05:06", "2001-02-03T04:5:06", "2001-02-03T04: 5:06",
 "2001-02-03 4:05:06", "2001-02-03 04:5:06", "2001-02-03 04: 5:06",
 "2001-02-03  04:05:06"].each do |s|
  Time.new(s, in: "UTC")
  p s
rescue ArgumentError
  p [s, :argument_error]
end
