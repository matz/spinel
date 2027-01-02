# A walk of an Enumerator runs its block in the caller's Fiber, so a Mutex or
# Monitor the caller holds is owned inside it, and one the block takes is the
# caller's. #next runs it in a Fiber of its own (#22058).
require "monitor"

MON = Monitor.new
again = Enumerator.new { |y| MON.synchronize { y << 1; y << 2 } }
p MON.synchronize { again.to_a }
MON.synchronize { again.each { |x| p x } }
p MON.synchronize { again.map { |x| x + 1 } }
p MON.synchronize { again.first }
p MON.synchronize { again.include?(2) }
p MON.mon_locked?

m = Mutex.new
owned = Enumerator.new { |y| y << m.owned? }
p m.synchronize { owned.to_a }
p m.synchronize { owned.map { |x| x } }
p m.synchronize { owned.each_with_index.to_a }
p m.synchronize { owned.inject { |a, b| a && b } }
p m.synchronize { owned.lazy.map { |x| x }.to_a }
p owned.to_a

# a walk inside a walk
outer = Enumerator.new { |y| owned.each { |x| y << x }; y << m.owned? }
p m.synchronize { outer.to_a }

# the block takes the lock, and the walk's caller lets it go
take = Enumerator.new { |y| m.lock; y << :locked }
p take.to_a, m.owned?
m.unlock
p m.locked?

# ... and the other way round
give = Enumerator.new { |y| m.unlock; y << m.locked? }
m.lock
p give.to_a

# a Mutex the caller holds is still locked to the block
begin
  m.synchronize { Enumerator.new { |y| m.lock; y << 1 }.to_a }
rescue ThreadError => e
  p e.message
end

# #next is another Fiber
p m.synchronize { owned.next }
begin
  MON.synchronize { again.next }
rescue ThreadError => e
  p e.class
end

# in a Fiber and in a Thread of the program's
p Fiber.new { m.synchronize { owned.to_a } }.resume
p Thread.new { m.synchronize { outer.to_a } }.value
p m.synchronize { Fiber.new { owned.to_a }.resume }
cv = ConditionVariable.new
ready = false
waiting = Queue.new
waits = Enumerator.new do |y|
  waiting << true
  cv.wait(m) until ready
  y << m.owned?
end
t = Thread.new { m.synchronize { waits.to_a } }
# The worker holds m until cv.wait releases it, so the signal cannot arrive early.
waiting.pop
m.synchronize { ready = true; cv.signal }
p t.value
