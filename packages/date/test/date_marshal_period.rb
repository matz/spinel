require "date"

date = Date.allocate
date.marshal_load([-1, 170076660, 0, 0, 0, 2299161.0])
puts date
p date.marshal_dump[0, 2]

future = Date.allocate
future.marshal_load([1, 100, 0, 0, 0, 2299161.0])
puts future
p future.marshal_dump[0, 2]

dt = DateTime.allocate
dt.marshal_load([-1, 213447716, 84600, 500000000, 3600, 2299161.0])
puts dt.iso8601(3)
p dt.marshal_dump[0, 2]

# Sub-second fraction sf is encoded and decoded in nanoseconds
half_sec = Date.new(2001, 2, 3) + Rational(1, 172800)
p half_sec.marshal_dump
loaded_half = Date.allocate
loaded_half.marshal_load(half_sec.marshal_dump)
p [loaded_half == half_sec, loaded_half.ajd == half_sec.ajd]

third_sec = Date.new(2001, 2, 3) + Rational(1, 86400 * 3)
p third_sec.marshal_dump
loaded_third = Date.allocate
loaded_third.marshal_load(third_sec.marshal_dump)
p [loaded_third == third_sec, loaded_third.ajd == third_sec.ajd]

# Negative cycle near INT64_MIN must not overflow in 64-bit raise mode
min_jd = Date.jd(-9223372036854775807)
min_dump = min_jd.marshal_dump
p min_dump[0, 2]
loaded_min = Date.allocate
loaded_min.marshal_load(min_dump)
p [loaded_min.jd == min_jd.jd, loaded_min.marshal_dump[0, 2]]
