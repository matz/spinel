# spinel: gc-stress
kw = {blocking: true}
p Fiber.new(**kw) { Fiber.current.blocking? }.resume
kw = {storage: {s: 1}, blocking: true}
p Fiber.new(**kw) { [Fiber[:s], Fiber.current.blocking?] }.resume
p Fiber.new(storage: (puts :store; {}), blocking: (puts :flag; false)) { 1 }.resume
p Fiber.new(pool: (puts :pool; true)) { 1 }.resume
begin
  Fiber.new(bad: (puts :bad; 1)) { 1 }
rescue => e
  p e.message
end
begin
  Fiber.new(blocking: (puts :flag; true))
rescue => e
  p e.message
end
begin
  Thread.new((puts :thread; 1))
rescue => e
  p e.class
end
begin
  Enumerator.new((puts :size; 1))
rescue => e
  p e.message
end
begin
  Enumerator.new(1, 2) { 1 }
rescue => e
  p e.message
end
begin
  Mutex.new(puts :mutex)
rescue => e
  p e.message
end

kw = {}
p Fiber.new(1, **kw) { 2 }.resume
def make_fiber(*xs)
  Fiber.new(*xs, blocking: true) { 2 }.resume
end
p make_fiber
begin
  make_fiber(1, 2)
rescue => e
  p e.message
end
def enum_size(*xs)
  Enumerator.new(*xs) { |y| y << 2 }.size
end
p enum_size(1), enum_size
begin
  enum_size(1, 2)
rescue => e
  p e.message
end
def fixed_and_splat(*xs)
  Enumerator.new(*xs, 3) { |y| y << 2 }.size
end
p fixed_and_splat
begin
  fixed_and_splat(1)
rescue => e
  p e.message
end
def keyword_options(**kw)
  p Thread.new(**kw) { |*args| args }.value
  p Enumerator.new(3, **kw) { |y| y << 1 }.size
rescue => e
  p e.message
end
keyword_options
keyword_options(x: 1)
