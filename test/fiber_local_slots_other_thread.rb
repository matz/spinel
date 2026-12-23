# thread[:x] of another thread is of the Fiber that runs in it
q = Queue.new; r = Queue.new
t = Thread.new do
  Thread.current[:root] = 0
  f = Fiber.new { Thread.current[:x] = 1; r << 1; q.pop; [Thread.current[:y], Thread.current[:x]] }
  a = f.resume
  r << 2
  q.pop
  [a, Thread.current[:y], Thread.current[:root], Thread.current.keys.sort]
end
r.pop
p t[:x], t[:root], t.key?(:x), t.key?(:root), t.keys, (t.fetch(:x) rescue $!.class), t.fetch(:root, 9)
t[:y] = 7
p t[:y], t.key?(:y)
q << 1
r.pop
p t[:x], t[:root], t.key?(:x), t.keys, t[:y]
t[:y] = 8
q << 1
p t.value
p t[:root], t[:y], t[:x], t.keys.sort
main = Thread.current
main[:m] = 1
p Fiber.new { [main[:m], Thread.new { main[:m] }.value, main.equal?(Thread.current)] }.resume
p Fiber.new { main[:f] = 2; [Thread.new { [main[:f], main[:m], main.keys] }.value, main[:f]] }.resume
p main[:f], main[:m]
u = Thread.new { Fiber.new { Thread.current[:z] = 1; Thread.current.kill }.resume }
u.join
p u[:z], u.keys
