# The Hashes of the _parse family and of deconstruct_keys hold their fields
# in the C extension's order: _parse sets a time's zone ahead of its hour,
# _iso8601 the day ahead of the year. A week without its day sets nothing.
require "date"

p Date._parse("2001-02-03T04:05:06.789+09:00")
p Date._parse("10:20 pm EST")
p Date._parse("Sat Aug 28 02:29:34 JST 1999")
%w[2001-02-03 --02-03 ---03 --02 2001-034 2001-W05-6 2001-W05 -W05-6 -W-6 2001-02 2001--03
   20010203 --0203 ----03 2001034 -034 2001W056 01W056 -W056 20010203T0405+0900
   2001-02-03T04:05:06.5Z 2001-W05T10:20 10:20:30Z 102030].each do |s|
  puts "#{s} #{Date._iso8601(s)}"
end
p Date._parse("Sat, 28 Aug 1999 02:55:50 +0000")
p Date._jisx0301("2001-02-03")
p Date._jisx0301("H13.02.03T04:05:06Z")
p Date._rfc3339("2001-02-03T04:05:06.007+00:00")
p Date.new(2001, 2, 3).deconstruct_keys(nil)
p DateTime.new(2001, 2, 3, 4, 5, 6, "+7").deconstruct_keys(nil)
begin
  Date.iso8601("2001-W05")
rescue Date::Error => e
  p e
end
p Date.iso8601("2001-W05-6")
