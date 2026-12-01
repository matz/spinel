# A thread that ends, raises or is killed while it holds a Mutex or a
# Monitor releases it, and a thread waiting in #lock takes it.
require "monitor"

m = Mutex.new
t = Thread.new { m.lock }
t.join(5)
p [:ended, m.locked?]

m = Mutex.new
ready = Queue.new
t = Thread.new { m.lock; ready << 1; sleep }
ready.pop
t.kill
t.join(5)
p [:killed, m.locked?]

m = Mutex.new
go = Queue.new
t = Thread.new { go.pop; m.lock; raise "boom" }
# (set before the thread can raise: a report on stderr the .expected lacks)
t.report_on_exception = false
go << 1
begin
  t.join(5)
rescue RuntimeError => e
  p [:raised, e.message, m.locked?]
end

m = Mutex.new
ready = Queue.new
release = Queue.new
t = Thread.new { m.lock; ready << 1; release.pop }
ready.pop
w = Thread.new { m.synchronize { :got } }
deadline = Time.now + 5
sleep 0.001 until w.status == "sleep" || Time.now > deadline
# (a waiter that never blocked in #lock tests nothing: a line the .expected lacks)
blocked = w.status == "sleep"
release << 1
got = w.join(5) ? w.value : :timeout
p [:waiter, blocked ? got : :waiter_not_blocked]
t.join(5)

# several locks, released in another order than taken: the rest stay held
a = Mutex.new
b = Mutex.new
c = Mutex.new
t = Thread.new { a.lock; b.lock; c.lock; b.unlock }
t.join(5)
p [:several, a.locked?, b.locked?, c.locked?]

# a Mutex unlocked before the end stays unlocked, and others can take it
d = Mutex.new
t = Thread.new { d.lock; d.unlock }
t.join(5)
p [:unlocked, d.locked?, d.try_lock]
d.unlock

mon = Monitor.new
t = Thread.new { mon.enter; mon.enter }
t.join(5)
p [:monitor, mon.mon_locked?]
mon.synchronize { p [:monitor_entered, mon.mon_owned?] }

# a Mutex locked in a Fiber of the thread
m = Mutex.new
t = Thread.new { Fiber.new { m.lock }.resume }
t.join(5)
p [:fiber, m.locked?]

# ConditionVariable#wait releases the Mutex and takes it again; the thread
# ends holding it
m = Mutex.new
cv = ConditionVariable.new
go = false
ready = Queue.new
t = Thread.new { m.lock; ready << 1; cv.wait(m) until go }
ready.pop
m.synchronize { go = true; cv.signal }
t.join(5)
p [:condvar, m.locked?]

# many threads, many locks
locks = Array.new(50) { Mutex.new }
threads = locks.each_slice(5).map { |group| Thread.new { group.each(&:lock); GC.start } }
threads.each { |th| th.join(5) }
p [:many, locks.count(&:locked?)]

# Mutexes that only their thread refers to, through a collection before the
# thread ends
done_q = Queue.new
threads = 10.times.map do
  Thread.new do
    3.times { Mutex.new.lock }
    junk = Array.new(2000) { |i| "x#{i}" * 4 }
    GC.start
    done_q << junk.size
  end
end
threads.each { |th| th.join(5) }
GC.start
p [:only_thread, done_q.size]

# a fork child: a Mutex that another thread holds is unlocked there, and a
# Mutex that thread locked and unlocked before the fork works as before
m = Mutex.new
used = Mutex.new
ready = Queue.new
t = Thread.new { used.synchronize { }; m.lock; ready << 1; sleep }
ready.pop
fr, fw = IO.pipe
pid = fork do
  fr.close
  fw.write [m.try_lock, m.owned?, used.synchronize { :used }].inspect
  fw.close
  exit!(0)
end
fw.close
child = fr.read
fr.close
Process.wait(pid)
p [:fork_child, child]
p [:fork_parent, m.locked?]
t.kill
t.join(5)
p [:fork_parent_after_kill, m.locked?]
