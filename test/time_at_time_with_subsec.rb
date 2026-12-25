# spinel: int64 -- a third of a second is kept exactly with 128-bit arithmetic alone; a 32-bit target keeps the nanosecond
# Time.at takes a Time alone, or with in:. With a subsecond argument after it
# the first must be a number, and a Time is none.
def try
  p yield
rescue TypeError, ArgumentError => e
  puts "#{e.class}: #{e.message}"
end

t = Time.at(5, 250_000)
try { Time.at(t, 500_000) }
try { Time.at(t, 0) }
try { Time.at(t, 1.5) }
try { Time.at(t, 5r) }
try { Time.at(t, 5, :millisecond) }
try { Time.at(t, 5, :nsec) }
try { Time.at(t, 5, in: "+09:00") }
try { Time.at(t, 5, :usec, in: "UTC") }
try { Time.at([t, 3][0], 500_000) }
args = [t, 500_000]
try { Time.at(*args) }
unit = [:usec, 1][0]
try { Time.at(t, 5, unit) }
try { Time.at([t, 3][0], 5, unit) }
try { Time.at([3, t][0], 5, unit).to_r }

# the arguments after it run before it is refused
def say(x, v) = (puts x; v)
try { Time.at(t, say("sub", 0)) }
try { Time.at(t, (puts "sub"; 1.5)) }
try { Time.at(t, say("sub", 0), :usec) }
try { Time.at(t, 5, in: say("zone", "UTC")) }
try { Time.at(t, 5, say("unit", unit)) }
try { Time.at(say("sec", t), say("sub", 0), in: say("zone", "UTC")) }
def each_once(t) = Time.at(t, yield)
try { each_once(t) { puts "block"; 0 } }
try { Time.at(t, say("sub", 0), say("unit", [:week, 1][0])) }
try { Time.at(t, 5, :week) }
week = [:week, 1][0]
try { Time.at([t, 3][0], 5, week) }
try { Time.at([t, 3][0], say("sub", 5), unit) }
try { Time.at(3, 5, week) }
try { Time.at(1r / 3, 5, unit).to_r }

# seconds of more than one type
def at(x) = Time.at(x, say("sub", 1))
[t, nil, "s", 5, 0.5, 1r / 3].each { |x| try { at(x).to_r } }
def at_ms(x) = Time.at(x, say("sub", 1), :millisecond)
[t, 5].each { |x| try { at_ms(x).to_r } }
def at_in(x) = Time.at(x, say("sub", 1.5), in: say("zone", "UTC"))
[t, 5].each { |x| try { at_in(x) } }
def at_week(x) = Time.at(x, say("sub", 1), :week)
[t, 5].each { |x| try { at_week(x) } }
try { Time.at(*[t, 5, :week]) }
[1, nil, "usec"].each { |u| try { Time.at([3, t][0], 5, u) } }
try { Time.at(*[3, 5, 1]) }

# alone, it is copied
try { Time.at(t).to_r }
try { Time.at([t, 3][0]).to_r }
try { Time.at(*[t]).to_r }
try { Time.at(t, in: "UTC").to_r }
try { Time.at(5, 500_000).to_r }
