# spinel: int64
# Time.at(sec, n, unit, in: zone) counts n in the unit named
def try
  t = yield
  puts "#{t.inspect} #{t.nsec} #{t.utc_offset}"
rescue => e
  puts "#{e.class}: #{e.message}"
end
try { Time.at(0, 5, :nsec, in: "UTC") }
try { Time.at(0, 5, :nanosecond, in: "+09:00") }
try { Time.at(0, 5, :usec, in: "UTC") }
try { Time.at(0, 5, :microsecond, in: 3600) }
try { Time.at(0, 5, :millisecond, in: "-02:30") }
try { Time.at(0, 1500, :millisecond, in: "UTC") }
try { Time.at(0, -5, :nsec, in: "UTC") }
try { Time.at(0, 1.5, :millisecond, in: "UTC") }
try { Time.at(0, 1/3r, :usec, in: "UTC") }
try { Time.at(1.5, 5, :nsec, in: "UTC") }
try { Time.at(3/2r, 5, :nsec, in: "UTC") }
try { Time.at(0, 2**40, :nsec, in: "UTC") }
# values the run time alone knows
unit = [:millisecond, 1][0]
zone = ["+01:00", 1][0]
sec = [7, "x"][0]
sub = [5, "x"][0]
try { Time.at(0, 5, unit, in: zone) }
try { Time.at(sec, sub, unit, in: zone) }
try { Time.at(sec, sub, :nsec, in: "UTC") }
h = { in: "UTC" }
try { Time.at(0, 5, :nsec, **h) }
try { Time.public_send(:at, 0, 5, :nsec, in: "UTC") }
# refused
try { Time.at(0, 5, :bad, in: "UTC") }
try { Time.at(0, 5, "nsec", in: "UTC") }
try { Time.at(0, 5, nil, in: "UTC") }
try { Time.at("0", 5, :nsec, in: "UTC") }
try { Time.at(0, "5", :nsec, in: "UTC") }
try { Time.at(0, nil, :nsec, in: "UTC") }
try { Time.at(0, 5, :nsec, in: "bad") }
try { Time.at("0", 5, :bad, in: "bad") }
try { Time.at(0, "5", :nsec, in: "bad") }
try { Time.at("0", "5", :nsec, in: "UTC") }
# the arguments run in order, ahead of any check
def v(x) = (puts "v #{x.inspect}"; x)
try { Time.at(v(0), v(5), v(:nsec), in: v("UTC")) }
try { Time.at(v(0), v(5), v(:bad), in: v("bad")) }
