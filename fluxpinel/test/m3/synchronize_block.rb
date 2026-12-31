require "monitor"

def check(lock, name)
  begin
    lock.send(name)
  rescue StandardError => e
    p [e.class, e.message]
  end
  begin
    lock.send(name, 1) { :ignored }
  rescue StandardError => e
    p [e.class, e.message]
  end
  p lock.is_a?(Monitor) ? lock.mon_locked? : lock.locked?
  p lock.send(name) { :held }
end

check(Mutex.new, :synchronize)
check(Monitor.new, :synchronize)
check(Monitor.new, :mon_synchronize)
