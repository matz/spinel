require "date"

Warning[:deprecated] = true
["\t", "\n", "\v", "\f", "\r", "T", "t", " "].each do |separator|
  parsed = Date._rfc3339("2001-02-03#{separator}04:05:06Z")
  p parsed.values_at(:year, :mon, :mday, :hour, :min, :sec, :offset)
end
p Date._rfc3339("2001-02-03\t\t04:05:06Z")
