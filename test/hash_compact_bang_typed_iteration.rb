h = {a: 1, b: nil, c: 3}
f = Fiber.new { h.each { |k, v| Fiber.yield(:ready) if v == 1 } }
p f.resume
p h.compact!
p h.compact!
p f.resume
p h
