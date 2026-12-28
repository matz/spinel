# spinel: int64
# Time.at with a count of a subsecond unit that does not fit a word in nanoseconds
def show(l)
  t = yield
  puts "#{l}: #{t.to_i} #{t.nsec}"
rescue StandardError => e
  puts "#{l}: #{e.class} #{e.message}"
end
B = 4611686018427387904
[:millisecond, :usec, :microsecond, :nsec, :nanosecond].each do |u|
  show("#{u} var") { Time.at(0, B, u) }
  show("#{u} neg") { Time.at(10, -B, u) }
end
show("ms") { Time.at(0, B, :millisecond) }
show("us") { Time.at(0, B, :usec) }
show("us max") { Time.at(0, 9223372036854775807, :usec) }
show("us min") { Time.at(0, -9223372036854775807, :usec) }
show("ns") { Time.at(0, B, :nsec) }
show("no unit") { Time.at(0, B) }
show("no unit neg") { Time.at(5, -B) }
show("in") { Time.at(0, B, in: "+09:00") }
show("unit in") { Time.at(0, B, :usec, in: "UTC") }
show("unit in ms") { Time.at(0, -B, :millisecond, in: "UTC") }
n = [B, 1.5, "x"]
show("boxed") { Time.at(0, n[0], :usec) }
show("boxed no unit") { Time.at(0, n[0]) }
show("boxed in") { Time.at(0, n[0], :millisecond, in: "+01:00") }
show("small neg") { Time.at(0, -1, :usec) }
show("small") { Time.at(1, 1_500_000, :usec) }
units = [:usec, "x", 1]
show("boxed unit") { Time.at(0, n[0], units[0]) }
show("boxed unit neg") { Time.at(0, -B, units[0]) }
show("boxed unit exact") { Time.at(0, [9007199254740993, "x"][0], units[0]) }
show("boxed unit not one") { Time.at(0, n[0], units[1]) }
show("boxed count not one") { Time.at(0, n[2], units[0]) }
show("boxed Float") { Time.at(0, n[1], units[0]) }
args = [0, B, :millisecond]
show("splat") { Time.at(*args) }
# (past a word: a Bignum, and a Float that has no fraction)
show("big") { Time.at(0, 2**64 + 1, :usec) }
show("big neg") { Time.at(0, -(2**64 + 1), :usec) }
show("big no unit") { Time.at(0, 2**64 + 1) }
show("big nsec") { Time.at(0, 2**80 + 7, :nsec) }
show("big in") { Time.at(0, 2**64 + 1, in: "UTC") }
show("Float in") { Time.at(0, 1.5, in: "UTC") }
show("Rational in") { Time.at(0, 3r / 2, in: "UTC") }
show("Float ms") { Time.at(0, 2.0**63, :millisecond) }
show("Float neg") { Time.at(0, -(2.0**63), :millisecond) }
show("Float us") { Time.at(0, 2.0**70, :usec) }
show("Float frac") { Time.at(0, 4503599627370497.5, :usec) }
show("Float small") { Time.at(0, 1e-3, :usec) }
u = [:usec, 1][0]
show("unit big") { Time.at(0, 2**64 + 1, u) }
show("unit Float") { Time.at(0, 2.0**70, u) }
# (the lowest second a word holds, reached by the count's borrow)
show("low edge") { Time.at(-9218760350836348420, -4611686018427387904, :millisecond) }
