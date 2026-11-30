# The ThreadError messages of an unlock by a Fiber that does not hold the
# lock: Mutex#unlock, ConditionVariable#wait and Mutex#sleep say "not
# locked" for a free Mutex and "locked by another thread/fiber" for one
# another thread or Fiber holds; Monitor#exit and #mon_exit say "current
# fiber not owner", and so does MonitorMixin#mon_exit.
require "monitor"

def try(label)
  yield
  puts "#{label}: ok"
rescue ThreadError => e
  puts "#{label}: #{e.message}"
end

m = Mutex.new
cv = ConditionVariable.new
try("unlock free") { m.unlock }
try("wait free") { cv.wait(m) }
try("wait(0) free") { cv.wait(m, 0) }
try("wait(0.01) free") { cv.wait(m, 0.01) }
try("sleep free") { m.sleep(0.01) }

go = Queue.new
ready = Queue.new
holder = Thread.new { m.lock; ready << 1; go.pop; m.unlock }
ready.pop
try("unlock other thread") { m.unlock }
try("wait other thread") { cv.wait(m) }
try("wait(0.01) other thread") { cv.wait(m, 0.01) }
try("sleep other thread") { m.sleep(0.01) }
go << 1
holder.join(5)

f = Fiber.new { m.lock; Fiber.yield; m.unlock }
f.resume
try("unlock other fiber") { m.unlock }
f.resume
p m.locked?

mon = Monitor.new
try("exit free") { mon.exit }
try("mon_exit free") { mon.mon_exit }
mholder = Thread.new { mon.enter; ready << 1; go.pop; mon.exit }
ready.pop
try("exit other thread") { mon.exit }
go << 1
mholder.join(5)

g = Fiber.new { mon.enter; Fiber.yield; mon.exit }
g.resume
try("exit other fiber") { mon.exit }
try("mon_exit other fiber") { mon.mon_exit }
g.resume
p mon.mon_locked?

mon.enter
mon.enter
try("exit owner") { mon.exit }
try("exit owner again") { mon.exit }
p mon.mon_locked?

# MonitorMixin#mon_exit calls Monitor#exit
class Guarded
  include MonitorMixin
  def initialize
    super()
  end
end
w = Guarded.new
try("mixin mon_exit free") { w.mon_exit }
w.mon_enter
w.mon_enter
try("mixin mon_exit owner") { w.mon_exit }
try("mixin mon_exit owner again") { w.mon_exit }
try("mixin mon_exit after") { w.mon_exit }
