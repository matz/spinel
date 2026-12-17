# Fiber.yield on a class value that dead code may also set to nil, or that
# a parameter shared with an Integer holds.
k = Fiber
k = nil if ARGV.size > 99
f = Fiber.new { k.yield(5); :d }
p f.resume
p f.resume

def id(v) = v
id(1)
g = Fiber.new { id(Fiber).yield(7, 8); :e }
p g.resume
p g.resume
