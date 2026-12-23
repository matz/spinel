# Time.new of a String with in:. The zone of in: is for a String that has none.
def t
  p yield
rescue ArgumentError, TypeError => e
  puts "#{e.class}: #{e.message}"
end
["UTC", "Z", "+09:00", "-02:30", "A", 3600, nil].each do |zone|
  t { time = Time.new("2000-01-02 03:04:05", in: zone); zone.nil? ? time.hour : [time, time.utc?, time.utc_offset] }
end
t { Time.new("2000-01-02 03:04:05.123456789", in: "UTC").nsec }
t { Time.new("2000-01-02T03:04:05Z", in: "UTC") }
t { Time.new("2000-01-02 03:04:05", in: "nope") }
t { Time.new("2000", in: "UTC") }
t { Time.new("junk", in: "UTC") }
t { Time.new("2000-13-02 03:04:05", in: "UTC") }
t { Time.new("2000-01-02 03:04:05", in: "UTC").getutc.to_i }
class Stamp < Time; end
t { [Stamp.new("2000-01-02 03:04:05", in: "UTC").class, Stamp.new("2000-01-02 03:04:05", in: "UTC").to_i] }
