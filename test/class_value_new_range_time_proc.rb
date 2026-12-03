# `new` on a Range, Time or Proc class read out of a container or through a
# parameter builds the value as the constant's own `new` does.
def id(v) = v

def err
  yield
rescue => e
  p [e.class, e.message]
end

r = [Range, 1][0].new(1, 5, true)
p r, r.to_a, r.class, r.exclude_end?
p id(Range).new("a", "c").to_a
p [Range, 1][0].new(1.5, 3).include?(2)
p [Range, 1][0].new(1, nil).first(2)
p [Range, 1][0].new(:a, :c).to_a
err { [Range, 1][0].new(1, "a") }
err { [Range, 1][0].new(1) }

t = [Time, 1][0].new(2000, 1, 2, 3, 4, 5, "+09:00")
p t.year, t.month, t.day, t.hour, t.min, t.sec, t.utc_offset
u = [Time, 1][0].new(2001, "feb", 3, 4, 5, 6.5, "UTC")
p u.month, u.sec, u.usec, u.utc?
v = id(Time).new(1999, 12, 31, 23, 59, 59, 3600)
p v.utc_offset, v.year
p [Time, 1][0].new(2000).month
p [Time, 1][0].new("2000-01-02 03:04:05 +00:00").day
p [Time, 1][0].new.is_a?(Time)
err { [Time, 1][0].new(2000, 13) }
err { [Time, 1][0].new(2000, 1, 1, 0, 0, 0, "bad") }
err { [Time, 1][0].new(1, 2, 3, 4, 5, 6, 7, 8) }

pr = [Proc, 1][0].new { |x| x * 2 }
p pr.call(4), pr.class, pr.lambda?
p id(Proc).new { |a, b| [a, b] }.call(1, 2)
err { [Proc, 1][0].new }

# keywords: Time.new reads in: and precision:, a new with none takes a Hash
t = [Time, 1][0].new(2000, 1, 2, in: "+09:00")
p t.utc_offset, t.day
p [Time, 1][0].new(in: "Z").utc?
p [Time, 1][0].new("2000-01-02 00:00:00", in: "+01:00")
p [Time, 1][0].new(2000, 1, 2, 3, 4, 5, precision: 3).sec
err { [Time, 1][0].new(2000, 1, 1, 0, 0, 0, "Z", in: "Z") }
err { [Time, 1][0].new(2000, foo: 1) }
p [Range, 1][0].new(1, 3, foo: 1)
err { [Random, 1][0].new(1, a: 2) }
h = {}
p [Range, 1][0].new(1, 3, **h)
