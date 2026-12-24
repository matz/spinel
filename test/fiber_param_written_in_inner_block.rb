# A Fiber block's parameter written in a block inside the body: it stays
# boxed, as the resume value it binds is
x = Fiber.new { |v| w = v + 1; [1].each { v = 2 }; [w, v] }
p x.resume(1)
y = Fiber.new { |v| Fiber.yield(v + 1); ARGV.each { v = 1.0 / 0 }; [:fin, v] }
p y.resume(1)
p y.resume
z = Fiber.new { |v| [1].each { v = 1.5 }; v * 2 }
p z.resume(4)
f = Fiber.new do
  t = Thread.new do
    tr = Fiber.current
    Fiber.new { |v| tr.transfer(v + 1); ARGV.each { v = 1.0 / 0 }; :fin }
  end
  t.value.class
end
p f.resume
