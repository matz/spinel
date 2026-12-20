h = {[1] => 1, [2] => nil, [3] => 3}
f = Fiber.new { h.each { |k, v| Fiber.yield(:ready) if v == 1 } }
p f.resume
p h.compact!
p h.compact!
p f.resume
p h

# Compacting the insertion order must also move cursors in suspended Fibers.
values = {1 => 1, 2 => nil, 3 => 3, 4 => nil, 5 => 5}
walker = Fiber.new do
  values.each do |key, value|
    p key
    Fiber.yield(:waiting) if key == 2
  end
  :done
end
p walker.resume
p values.compact!
p values.keys
p walker.resume
