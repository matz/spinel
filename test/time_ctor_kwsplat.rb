# A `**hash` operand to Time's keyword constructors (Time.new, Time.at,
# Time.now) passes its keys as keywords: an empty hash passes nothing, `in:`
# is the zone, `precision:` is taken, and any other key raises CRuby's
# `unknown keyword`. The hash comes through a method parameter, so the call
# is decided at run time.

def show
  yield
rescue => e
  p [e.class, e.message]
end

def tn(h) = Time.new(2024, 5, 6, **h)
p tn({}).month
p tn({ in: "+09:00" }).utc_offset
p tn({ in: -3600 }).utc_offset
p tn({ in: nil }).day
p tn({ in: "UTC" }).utc?
p tn({ in: "Z" }).utc_offset
p tn({ precision: 3 }).year
p tn({ in: "+01:00", precision: 3 }).utc_offset
p tn(nil).month
show { tn({ foo: 1 }) }
show { tn({ in: "+01:00", foo: 1 }) }
show { tn({ foo: 1, bar: 2 }) }
show { tn({ "in" => 1 }) }
show { tn({ in: "bogus" }) }

# an object that converts with to_hash
class ZoneOpts
  def to_hash = { in: "+04:00" }
end
p tn(ZoneOpts.new).utc_offset

# a literal hash local
opts = {}
p Time.new(2024, 1, 1, **opts).year
zone = { in: "+09:00" }
p Time.new(2024, 1, 1, **zone).utc_offset

# Time.new with no fields reads the current time in the zone
def tz(h) = Time.new(**h)
p tz({ in: "+02:00" }).utc_offset
p tz({}).class
p tz({ precision: 3 }).class

# Time.at
def ta(x, h) = Time.at(x, **h)
p ta(0, {}).to_i
p ta(0, { in: "+09:00" }).hour
p ta(100, { in: 3600 }).utc_offset
p ta(0, { in: nil }).to_i
show { ta(0, { precision: 1 }) }

# Time.now
def tw(h) = Time.now(**h)
p tw({}).class
p tw({ in: "+05:00" }).utc_offset
p tw({ in: -7200 }).utc_offset
show { tw({ x: 1 }) }

# a splat beside the `**`: each count of fields, and the zone given both ways
def ts(*args, **opts) = Time.new(*args, **opts)
p ts(2024, 1, 1).year
p ts(2024, 1, 1, in: "+09:00").utc_offset
p ts(2024, 1, 1, in: 3600).utc_offset
p ts(2024, 1, 1, in: nil).year
p ts(2024, 1, 1, precision: 3).day
p ts(in: "+02:00").utc_offset
p ts.class
p ts(2024, 1, 1, 0, 0, 0, "+09:00", in: nil).utc_offset
p ts(2024, 1, 1, 0, 0, 0, "+09:00", precision: 1).utc_offset
show { ts(2024, 1, 1, 0, 0, 0, "+09:00", in: "+01:00") }
show { ts(2024, 1, 1, 0, 0, 0, "+09:00", 1) }
show { ts(2024, bad: 1, worse: 2) }

# the same through public_send
def tp(*args, **opts) = Time.public_send(:new, *args, **opts)
p tp(2024, 1, 1).year
p tp(2024, 1, 1, in: "+09:00").utc_offset
show { tp(2024, foo: 1) }
def tpa(*args, **opts) = Time.public_send(:at, *args, **opts)
p tpa(0, in: "+09:00").hour
klass = Time
p klass.public_send(:new, 2024, 1, 1, **opts).year

# a `**` operand that runs code: the positionals are read before it, as CRuby
# reads them
year = 2000
p Time.new(year, **(year = 2001; {})).year
def zone_and_year = (@yr = 1999; { in: "+01:00" })
@yr = 2000
p Time.new(@yr, **zone_and_year).year
fields = [2024, 3]
p Time.new(*fields, **(fields = [1999]; {})).month
lim = 1
p 1.step(lim, **(lim = 3; {})).to_a

# another class's `now` does not stand for Time's
class Clock
  def self.now(**k) = [:clock, k]
end
klass_t = Time
p klass_t.now(**zone).utc_offset
p Clock.now(**zone)
