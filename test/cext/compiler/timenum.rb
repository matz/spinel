require_relative "timenum"

def show(seconds, offset)
  t = TimeNum.build(seconds, offset)
  p [t.to_i, t.nsec, t.utc?, offset.nil? ? :local : t.utc_offset]
rescue ArgumentError => e
  p [e.class, e.message]
end

show(42, nil)
show(-1.25, 0)
show(Rational(3, 4), 3600)
show(0, "+05:45")
show(1, "UTC")
show(1, -86400)
