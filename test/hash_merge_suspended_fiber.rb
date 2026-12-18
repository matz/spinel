h = {a: 1}
src = {a: 2}
f = Fiber.new { h.update(src) { Fiber.yield(:waiting); 3 } }
p f.resume
begin
  h[:b] = 4
rescue RuntimeError
  p :guarded
end
p f.resume
h[:b] = 5
p h

h = {a: 1}
src = {a: 2}
f = Fiber.new { h.update(src) { Fiber.yield(:waiting); raise "stop" } }
p f.resume
begin
  src[:b] = 4
rescue RuntimeError
  p :source_guarded
end
begin
  h.replace({})
rescue RuntimeError
  p :dest_guarded
end
begin
  f.resume
rescue RuntimeError => e
  p e.message
end
h[:b] = 4
src[:b] = 5
p h, src
