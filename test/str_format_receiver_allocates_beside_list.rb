# spinel: gc-stress
# The format of `fmt % [args]` is built by code that allocates while the
# argument list, converted for the formatter, may already be made: the list
# has to survive the format's allocations.

p((Object.new; "%d") % [42])
p((Object.new; "%10.3f") % [Float::INFINITY])
p((Object.new; "%2$*1$d|") % [5, 42])
list = ["a", "b"]
p((Object.new; "Known: %s") % [list.join(", ")])
p((Object.new; "%s and %s") % ["x", "y"])
p((Object.new; "%s/%d") % ["mixed", 7])
p((Object.new; "%.2f %.1f") % [1.5, 2.25])
p((Object.new; "%s") % "one")
p((Object.new; "%05d") % 12)
p((Object.new; "%s-%s") % list)

def pick(f)
  (f ? (Object.new; "%d+%d") : (Object.new; "%d*%d")) % [3, 4]
end
p pick(true)
p pick(false)

i = 0
while i < 3
  p((Object.new; "%d:%s") % [i, "v" * (i + 1)])
  i += 1
end
