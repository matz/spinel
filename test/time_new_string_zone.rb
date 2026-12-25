# the zone of a String Time.new reads takes every form `in:` does
def t
  puts yield.inspect
rescue => e
  puts "#{e.class}: #{e.message}"
end
["+09:00", "+0900", "+09", "+09:00:30", "+090030", "-0330", "-00:00", "A", "M", "N", "Y", "J", "Z", "z", "utc", "UTC", "GMT", "xx", "+9", "+9:00", "+09:0", "+09:60", "+0960", "+25:00"].each do |z|
  print z, " "
  t { Time.new("2000-01-01 00:00:00 #{z}") }
  t { Time.new("2000-01-01 00:00:00.5#{z}") }
end
t { Time.new("2000-01-01 00:00:00 +0900", in: "+01:00") }
t { Time.new("2000-01-01 00:00:00\t+09:00") }
t { Time.new("2000-13-01 00:00:00 xx") }
t { Time.new("2000-13-01 00:00:00 +25:00") }
t { Time.new("2000-01-32 00:00:00 xx") }
t { Time.new("2000-01-01 00:00:00 +09:00\n") }
t { Time.new("2000-01-01 00:00:00 ") }
t { Time.new(" 2000-01-01 00:00:00 +0900") }
