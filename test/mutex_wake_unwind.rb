# spinel: not-cruby -- CRuby 4.0.10 loses a Mutex wakeup when a woken waiter is killed or raised at
require "timeout"

# 1. A woken waiter is killed while another waiter is queued behind it.
stuck_kill = 0
300.times do
  m = Mutex.new
  m.lock
  a = Thread.new { m.synchronize {} }
  Thread.pass until a.stop?
  b = Thread.new { m.synchronize { 1 } }
  Thread.pass until b.stop?
  m.unlock
  a.kill
  unless b.join(2)
    stuck_kill += 1
    break
  end
  a.join(2)
end
puts "kill: #{stuck_kill}"

# 2. A woken waiter is raised at while another waiter is queued behind it.
stuck_raise = 0
300.times do
  m = Mutex.new
  m.lock
  a = Thread.new do
    begin
      m.synchronize {}
    rescue RuntimeError
      :caught
    end
  end
  Thread.pass until a.stop?
  b = Thread.new { m.synchronize { 2 } }
  Thread.pass until b.stop?
  m.unlock
  a.raise(RuntimeError, "boom")
  unless b.join(2)
    stuck_raise += 1
    break
  end
  a.join(2)
end
puts "raise: #{stuck_raise}"

# 3. Two queued waiters unwind in sequence and the third waiter takes the mutex.
stuck_chain = 0
150.times do
  m = Mutex.new
  m.lock
  a = Thread.new { m.synchronize {} }
  Thread.pass until a.stop?
  b = Thread.new do
    begin
      m.synchronize {}
    rescue RuntimeError
      :caught
    end
  end
  Thread.pass until b.stop?
  c = Thread.new { m.synchronize { 3 } }
  Thread.pass until c.stop?
  m.unlock
  a.kill
  b.raise(RuntimeError, "boom")
  unless c.join(2)
    stuck_chain += 1
    break
  end
  a.join(2)
  b.join(2)
end
puts "chain: #{stuck_chain}"

# 4. A waiter timed out via Timeout.timeout while another waiter is queued behind it.
stuck_timeout = 0
40.times do
  m = Mutex.new
  m.lock
  a = Thread.new do
    begin
      Timeout.timeout(0.001) { m.synchronize {} }
    rescue Timeout::Error
      :timed_out
    end
  end
  Thread.pass until a.stop?
  b = Thread.new { m.synchronize { 4 } }
  Thread.pass until b.stop?
  sleep 0.001
  m.unlock
  unless b.join(2)
    stuck_timeout += 1
    break
  end
  a.join(2)
end
puts "timeout: #{stuck_timeout}"

# 5. Mutex#sleep and ConditionVariable#wait re-acquire and release the mutex when killed or raised at.
stuck_sleep = 0
80.times do
  m = Mutex.new
  entered = false
  a = Thread.new do
    m.synchronize do
      entered = true
      m.sleep(10)
    end
  end
  Thread.pass until entered && a.stop?
  m.lock
  b = Thread.new { m.synchronize { 5 } }
  Thread.pass until b.stop?
  a.kill
  m.unlock
  unless b.join(2)
    stuck_sleep += 1
    break
  end
  a.join(2)
end
puts "sleep_kill: #{stuck_sleep}"

stuck_cv = 0
80.times do
  m = Mutex.new
  cv = ConditionVariable.new
  entered = false
  a = Thread.new do
    begin
      m.synchronize do
        entered = true
        cv.wait(m, 10)
      end
    rescue RuntimeError
      :caught
    end
  end
  Thread.pass until entered && a.stop?
  m.lock
  b = Thread.new { m.synchronize { 6 } }
  Thread.pass until b.stop?
  cv.signal
  a.raise(RuntimeError, "cv")
  m.unlock
  unless b.join(2)
    stuck_cv += 1
    break
  end
  a.join(2)
end
puts "cv_raise: #{stuck_cv}"

# 6. A masked RuntimeError under Thread.handle_interrupt keeps the waiter in Mutex#lock.
m = Mutex.new
m.lock
got = false
caught = false
a = Thread.new do
  begin
    Thread.handle_interrupt(RuntimeError => :never) do
      m.synchronize { got = true }
    end
  rescue RuntimeError
    caught = true
  end
end
Thread.pass until a.stop?
b = Thread.new { m.synchronize { 7 } }
Thread.pass until b.stop?
a.raise(RuntimeError, "masked")
m.unlock
a.join(2)
b_val = b.join(2) ? b.value : nil
puts "masked: #{got} #{caught} #{b_val} #{m.locked?}"
