# Loading Date and Time timestamp scalars through Psych.safe_load (when
# permitted) and Psych.unsafe_load, matching CRuby's Psych::ScalarScanner.
require "yaml"
require "date"

[
  ["d: 2025-01-06\n", [Date]],
  ["d: 2025-01-06\n", [Date, Time]],
  ["t: 2025-01-06T10:00:00+02:00\n", [Time]],
  ["d: 2025-01-06\n", []]
].each do |src, classes|
  begin
    p YAML.safe_load(src, permitted_classes: classes)
  rescue Psych::DisallowedClass => e
    puts "#{e.class}: #{e.message}"
  end
end

# Date scalars: valid, Gregorian, single-digit, invalid fallbacks, tags, keys
[
  "d: 2025-01-06",
  "d: 2025-1-6",
  "d: 2024-02-29",
  "d: 1582-10-10",
  "d: 0000-01-01",
  "d: 2025-02-30",
  "d: 2025-00-01",
  "d: 2025-01-00",
  "d: 2023-02-29",
  "d: 1500-02-29",
  "d: !!timestamp 2025-01-06",
  "d: !!timestamp \"2025-01-06\"",
  "[!!timestamp 2025-01-06, 2025-01-07]",
  "2025-01-06: ok",
  "a: &d 2025-01-06\nb: *d\n"
].each do |src|
  v = Psych.safe_load(src, permitted_classes: [Date], aliases: true)
  puts "#{src.inspect} => #{v.inspect}"
end

p Psych.safe_load("d: 2025-01-06", permitted_classes: ["Date"])
p Psych.unsafe_load("d: 2025-01-06")
p Psych.safe_load("a: \"2025-01-06\"\nb: !!str 2025-01-06\n", permitted_classes: [])

# Unpermitted Date (even invalid) still raises DisallowedClass
["d: 2025-01-06", "d: 2025-02-30", "d: !!timestamp 2025-01-06"].each do |src|
  begin
    Psych.safe_load(src, permitted_classes: [])
  rescue Psych::DisallowedClass => e
    puts "unpermitted #{src.inspect} => #{e.class}: #{e.message}"
  end
end

# Time scalars: UTC, offsets, fractional seconds, rollover, invalid fallbacks, tags, keys
[
  "t: 2025-01-06T10:00:00Z",
  "t: 2025-01-06t10:00:00Z",
  "t: 2025-01-06 10:00:00Z",
  "t: 2025-01-06  10:00:00Z",
  "t: 2025-01-06\t10:00:00Z",
  "t: 2025-01-06 9:05:03 Z",
  "t: 2025-01-06T10:00:00+02:00",
  "t: 2025-01-06T10:00:00-05:30",
  "t: 2025-01-06T10:00:00-0530",
  "t: 2025-01-06T10:00:00+02",
  "t: 2025-01-06T10:00:00-00:00",
  "t: 2025-01-06T10:00:00-00:30",
  "t: 2025-01-06T10:00:00 +02:00",
  "t: 2025-01-06T10:00:00.5Z",
  "t: 2025-01-06T10:00:00.123456Z",
  "t: 2025-01-06T10:00:00.123456789Z",
  "t: 2025-01-06T10:00:00.000001001Z",
  "t: 2025-01-06T10:00:00.Z",
  "t: 2025-01-06T10:00:00.123456789+02:00",
  "t: 2025-01-06T10:00:00.000001001+02:00",
  "t: 1969-12-31T23:59:59.5Z",
  "t: -0001-01-01T00:00:00Z",
  "t: 2025-02-30T10:00:00Z",
  "t: 2025-01-06T24:00:00Z",
  "t: 2025-01-06T24:00:00.5Z",
  "t: 2025-01-06T24:01:00Z",
  "t: 2025-01-06T24:00:01Z",
  "t: 2025-01-06T24:00:00+02:00",
  "t: 2025-01-06T24:01:00+02:00",
  "t: 2025-01-06 24:01:00",
  "t: 2025-01-06T25:00:00Z",
  "t: 2025-01-06T10:00:00+25:00",
  "t: !!timestamp 2025-01-06T10:00:00Z",
  "t: !!timestamp \"2025-01-06T10:00:00+02:00\"",
  "[2025-01-06T10:00:00Z, 2025-01-06T10:00:00+02:00]",
  "2025-01-06T10:00:00Z: ok"
].each do |src|
  v = Psych.safe_load(src, permitted_classes: [Time])
  puts "#{src.inspect} => #{v.inspect}"
end

p Psych.safe_load("t: 2025-01-06T10:00:00Z", permitted_classes: ["Time"])
p Psych.unsafe_load("t: 2025-01-06T10:00:00+02:00")

# Naive timestamps (no zone): local Time at the same UTC epoch (checked TZ-independently)
["2025-01-06 10:00:00", "2025-01-06 10:00:00.5", "2025-01-06 10:00:00.000001001", "1969-12-31 23:59:59.5"].each do |s|
  t = Psych.safe_load("t: #{s}", permitted_classes: [Time])["t"]
  p [s, t.class, t.utc?, t.to_i, t.subsec, t.getutc, t.utc_offset == Time.at(t.to_i).utc_offset]
end

# Sub-nanosecond fractions near 1s stay Time (exact nanosecond precision, no float rounding)
[
  "2025-01-06T10:00:00.99999999999999999Z",
  "2025-01-06 10:00:00.99999999999999999",
  "2025-01-06T10:00:00.99999999999999999+02:00"
].each do |s|
  t = Psych.safe_load("t: #{s}", permitted_classes: [Time])["t"]
  p [s, t.class, t.utc?, t.to_i, t.nsec]
end

# Unpermitted Time (even invalid) still raises DisallowedClass
["t: 2025-01-06T10:00:00Z", "t: 2025-01-06T25:00:00Z", "t: !!timestamp 2025-01-06T10:00:00Z"].each do |src|
  begin
    Psych.safe_load(src, permitted_classes: [])
  rescue Psych::DisallowedClass => e
    puts "unpermitted #{src.inspect} => #{e.class}: #{e.message}"
  end
end
