# spinel: int64
# a Time field past the width CRuby keeps it in is "argument out of range", one within it is named
def t
  puts yield.utc.to_s
rescue ArgumentError, RangeError => e
  puts "#{e.class}: #{e.message}"
end
[-1, 0, 13, 15, 16, 25, 31, 32, 60, 61, 63, 64, 2**40, -2**40].each do |v|
  puts v
  t { Time.utc(2000, v) }
  t { Time.utc(2000, 1, v) }
  t { Time.utc(2000, 1, 1, v) }
  t { Time.utc(2000, 1, 1, 0, v) }
  t { Time.utc(2000, 1, 1, 0, 0, v) }
  t { Time.new(2000, 1, v, 0, 0, 0, "+00:00") }
end
t { Time.local(2000, 1, 32) }
t { Time.utc(2000, 13, 32) }
t { Time.utc(2000, 13, 0) }
# hour 24 is the next midnight alone
t { Time.utc(2000, 1, 1, 24) }
t { Time.utc(2000, 1, 1, 24, 1) }
t { Time.utc(2000, 1, 1, 24, 0, 1) }
# a String's fields are named
t { Time.new("2000-01-32 00:00:00") }
t { Time.new("2000-13-01 00:00:00") }
t { Time.new("2000-01-01 24:01:00") }
t { Time.new("2000-01-01 99:00:00 UTC") }
t { Time.new("2000-01-01 24:01:00 +09:00") }
t { Time.new("2000-01-32 00:00:00 xx") }
["2000-13-32 00:00:00", "2000-13-00 00:00:00", "2000-01-00 00:00:00", "2000-13-32 25:00:00", "2000-13-01 25:61:61"].each { |x| t { Time.new(x) } }
