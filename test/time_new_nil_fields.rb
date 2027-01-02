# a nil civil field is its default beside a zone too, and its expression runs
def say(x) = (puts "ran #{x.inspect}"; x)
def none = puts("none")

p Time.new(2013, 3, 17, nil, nil, nil, "+03:00")
p Time.new(2013, 3, 17, nil, nil, nil, in: "+03:00")
p Time.new(2013, nil, nil, 1, nil, 3, "+03:00")
p Time.new(2013, nil, 4, nil, nil, nil, in: 3600)
p Time.new(2013, nil, nil, nil, nil, nil, 3600)
p Time.new(2013, 3, 17, nil, nil, 1.5r, "+01:00").subsec
zone = [nil, "UTC"][1]
p Time.new(2013, 3, 17, nil, nil, nil, zone)
t = Time.new(2013, 3, 17, nil, nil, nil, nil)
p [t.month, t.day, t.hour, t.min, t.sec]

# the month by its name, with an Integer zone
p Time.new(2013, "mar", 17, in: 3600)

# a field whose value is nil still runs, in order
p Time.utc(2013, none, 4, none)
p Time.new(say(2013), none, say(4), nil, none, nil, say("+01:00"))

# a nil year raises
begin
  Time.new(nil, 3, 4, nil, nil, nil, "+01:00")
rescue TypeError => e
  puts e.message
end

# ...in the forms without a zone, or with an Integer one, too
def note(n, v = nil) = (puts n; v)
def told(n) = puts(n)
p Time.utc(2013, told("month"), told("day"))
p Time.utc(note("year", 2013), told("month"), note("day", 4), told("hour"), note("min", 5))
p Time.new(2013, told("month"), told("day"), told("hour"), in: 3600)
p Time.new(note("year", 2013), told("month"), note("day", 7), nil, told("min"), nil, 3600)
p Time.utc(2013, told("month"), told("day"), 1, 2, 3, note("usec", 250)).usec
p Time.utc(2013, told("month"), told("day"), 1, 2, 1.5).subsec
