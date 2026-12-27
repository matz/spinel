# Mutex#sleep: gives the lock up, and takes it again
m = Mutex.new
m.lock
p m.sleep(0.001).class, m.locked?, m.owned?
begin
  Mutex.new.sleep(0.001)
rescue ThreadError => e
  p e.class
end
[[1, 2], [-1], ["x"]].each do |args|
  m.sleep(*args)
rescue ArgumentError, TypeError => e
  p e.class
end
p m.owned?
woken = false
t = Thread.new { m.synchronize { woken = m.sleep.is_a?(Integer) } }
taken = false
m.unlock
Thread.pass until t.stop?
m.synchronize { taken = true }
t.wakeup
t.join
p woken, taken
begin
  Mutex.new(1)
rescue ArgumentError => e
  p e.message
end
