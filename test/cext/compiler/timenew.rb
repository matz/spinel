require_relative "timenew"
[false, true].each do |nano|
  [-1, 0, 123456, 1500000001].each do |part|
    t = TimeNew.make(-2, part, nano)
    p [t.class, t.to_i, t.nsec, t.utc?]
  end
end
[nil, true, 0, 3600, -12600, 86400, -86400].each do |zone|
  t = TimeNew.zoned(zone)
  p [t.to_i, t.nsec, t.utc?, zone.nil? ? :local : t.utc_offset]
rescue ArgumentError => e
  puts e.message
end
before = Time.now.to_i
now = TimeNew.current
p before <= now.to_i && now.to_i <= Time.now.to_i, now.nsec.between?(0, 999999999)
