# The freeze of a Thread, a Fiber, a Mutex and a ConditionVariable: the
# object reads as frozen, and a write of an instance variable raises.

def frozen_after(x)
  before = x.frozen?
  [before, x.freeze.equal?(x), x.frozen?]
end

u = Thread.new { 1 }
u.join
p frozen_after(u), u.value
g = Fiber.new { 2 }
p frozen_after(g), g.resume
p frozen_after(Mutex.new), frozen_after(ConditionVariable.new)

m = Mutex.new.freeze
p m.synchronize { :held }, m.locked?

# the main thread and the root fiber
t = Thread.current
t.instance_variable_set(:@a, 1)
p frozen_after(t), frozen_after(Fiber.current)
GC.start
p t.frozen?, Fiber.current.frozen?, Thread.main.frozen?
begin
  t.instance_variable_set(:@a, 2)
rescue => e
  p e.class
end
p t.instance_variable_get(:@a)
