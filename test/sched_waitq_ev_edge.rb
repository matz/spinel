require "fiber"

# 1. Contended Mutex waiters with middle raise/kill and clean handoff
m = Mutex.new
m.lock
mutex_done = 0
mutex_rescued = 0
mutex_killed_ensure = 0
m_ready = Queue.new

mt1 = Thread.new do
  m_ready << :t1
  m.synchronize { mutex_done += 1 }
end
mt2 = Thread.new do
  m_ready << :t2
  begin
    m.synchronize { mutex_done += 100 }
  rescue RuntimeError => e
    mutex_rescued += 1 if e.message == "mtx-boom"
  end
end
mt3 = Thread.new do
  m_ready << :t3
  begin
    m.synchronize { mutex_done += 1000 }
  ensure
    mutex_killed_ensure += 1
  end
end
mt4 = Thread.new do
  m_ready << :t4
  m.synchronize { mutex_done += 10 }
end

4.times { m_ready.pop }
until mt1.stop? && mt2.stop? && mt3.stop? && mt4.stop?
  Thread.pass
end

mt2.raise(RuntimeError, "mtx-boom")
mt3.kill
mt2.join
mt3.join
m.unlock
mt1.join
mt4.join
puts "mutex: done=#{mutex_done} rescued=#{mutex_rescued} killed_ensure=#{mutex_killed_ensure}"

# 2. Queue pop waiters: num_waiting, timeout, raise, kill, close
q = Queue.new
q_timeout_res = :unset
q_rescued = 0
q_killed_ensure = 0
q_closed_vals = []
q_mu = Mutex.new

qt1 = Thread.new do
  v = q.pop
  q_mu.synchronize { q_closed_vals << v }
end
qt3 = Thread.new do
  begin
    q.pop
  rescue RuntimeError => e
    q_rescued += 1 if e.message == "q-boom"
  end
end
qt4 = Thread.new do
  begin
    q.pop
  ensure
    q_killed_ensure += 1
  end
end
qt5 = Thread.new do
  v = q.pop
  q_mu.synchronize { q_closed_vals << v }
end

until q.num_waiting == 4
  Thread.pass
end
qt2 = Thread.new do
  q_timeout_res = q.pop(timeout: 0.1)
end
until q.num_waiting == 5
  Thread.pass
end
nw_before = q.num_waiting
qt2.join
qt3.raise(RuntimeError, "q-boom")
qt3.join
qt4.kill
qt4.join
until q.num_waiting == 2
  Thread.pass
end
nw_mid = q.num_waiting
q << :ok
q.close
qt1.join
qt5.join
nw_after = q.num_waiting
puts "queue: nw=#{nw_before},#{nw_mid},#{nw_after} tmo=#{q_timeout_res.inspect} rescued=#{q_rescued} killed=#{q_killed_ensure} vals=#{q_closed_vals.map(&:inspect).sort.join(',')}"

# 3. SizedQueue push waiters: num_waiting, timeout, raise, max=, clear
sq = SizedQueue.new(1)
sq << :first
sq_tmo = :unset
sq_rescued = 0
sq_pushed = 0
sq_mu = Mutex.new

sp1 = Thread.new do
  sq << :p1
  sq_mu.synchronize { sq_pushed += 1 }
end
sp3 = Thread.new do
  begin
    sq << :p3
  rescue RuntimeError => e
    sq_rescued += 1 if e.message == "sq-boom"
  end
end
sp4 = Thread.new do
  sq << :p4
  sq_mu.synchronize { sq_pushed += 1 }
end

until sq.num_waiting == 3
  Thread.pass
end
sp2 = Thread.new do
  sq_tmo = sq.push(:p2, timeout: 0.1)
end
until sq.num_waiting == 4
  Thread.pass
end
sq_nw1 = sq.num_waiting
sp2.join
sp3.raise(RuntimeError, "sq-boom")
sp3.join
until sq.num_waiting == 2
  Thread.pass
end
sq_nw2 = sq.num_waiting
sq.max = 2
until sq.num_waiting == 1
  Thread.pass
end
sq_nw3 = sq.num_waiting
sq.clear
sp1.join
sp4.join
sq_nw4 = sq.num_waiting
puts "szqueue: nw=#{sq_nw1},#{sq_nw2},#{sq_nw3},#{sq_nw4} tmo=#{sq_tmo.inspect} rescued=#{sq_rescued} pushed=#{sq_pushed}"

# 4. ConditionVariable: timeout, raise (reacquires mutex), kill, signal, broadcast
cvm = Mutex.new
cv = ConditionVariable.new
cv_ready = Queue.new
cv_tmo = :unset
cv_rescued_owned = false
cv_killed_ensure = 0
cv_woken = 0

ct1 = Thread.new do
  cvm.synchronize do
    cv_ready << 1
    cv.wait(cvm)
    cv_woken += 1
  end
end
ct3 = Thread.new do
  cvm.synchronize do
    cv_ready << 3
    begin
      cv.wait(cvm)
    rescue RuntimeError => e
      cv_rescued_owned = (e.message == "cv-boom" && cvm.owned?)
    end
  end
end
ct4 = Thread.new do
  cvm.synchronize do
    cv_ready << 4
    begin
      cv.wait(cvm)
    ensure
      cv_killed_ensure += 1
    end
  end
end
ct5 = Thread.new do
  cvm.synchronize do
    cv_ready << 5
    cv.wait(cvm)
    cv_woken += 1
  end
end

4.times { cv_ready.pop }
until ct1.stop? && ct3.stop? && ct4.stop? && ct5.stop?
  Thread.pass
end
ct2 = Thread.new do
  cvm.synchronize do
    cv_ready << 2
    cv_tmo = cv.wait(cvm, 0.1)
  end
end
cv_ready.pop
ct2.join
ct3.raise(RuntimeError, "cv-boom")
ct3.join
ct4.kill
ct4.join
cvm.synchronize { cv.signal }
cvm.synchronize { cv.broadcast }
ct1.join
ct5.join
puts "condvar: tmo=#{cv_tmo.inspect} rescued_owned=#{cv_rescued_owned} killed=#{cv_killed_ensure} woken=#{cv_woken}"

# 5. Thread#join waiters: timeout, raise, multiple joiners + main join
j_gate = Queue.new
target = Thread.new { j_gate.pop; :done }
j_tmo = :unset
j_rescued = 0
j_ok = 0
j_mu = Mutex.new

jt1 = Thread.new { j_tmo = target.join(0.03) }
jt2 = Thread.new do
  begin
    target.join
  rescue RuntimeError => e
    j_rescued += 1 if e.message == "join-boom"
  end
end
jt3 = Thread.new do
  r = target.join
  j_mu.synchronize { j_ok += 1 if r == target }
end
jt4 = Thread.new do
  r = target.join
  j_mu.synchronize { j_ok += 1 if r == target }
end

until jt1.stop? && jt2.stop? && jt3.stop? && jt4.stop?
  Thread.pass
end
jt1.join
jt2.raise(RuntimeError, "join-boom")
jt2.join
j_gate << :go
main_j = target.join
jt3.join
jt4.join
puts "join: tmo=#{j_tmo.inspect} rescued=#{j_rescued} ok=#{j_ok} main=#{main_j == target} val=#{target.value}"

# 6. Fiber + rescue/ensure/catch inside sleeping & blocked threads + transfer termination
f_log = []
f_gate = Queue.new
ft = Thread.new do
  catch(:outer) do
    begin
      child = Fiber.new do
        begin
          f_gate << :in_fiber
          sleep 5
        rescue RuntimeError => e
          f_log << "child_rescued:#{e.message}"
          Fiber.yield(:yielded_after_rescue)
        ensure
          f_log << "child_ensure"
        end
        :child_done
      end
      r1 = child.resume
      f_log << "r1:#{r1}"
      r2 = child.resume
      f_log << "r2:#{r2}"
      throw(:outer, :caught_ok)
    ensure
      f_log << "thread_ensure"
    end
  end
end
f_gate.pop
until ft.stop?
  Thread.pass
end
ft.raise(RuntimeError, "fiber-sleep-boom")
f_res = ft.value
puts "fiber_thread: res=#{f_res} log=#{f_log.join(',')}"

# Transferred fiber termination restores the return fiber's exception handlers and GC roots
t_log = []
root_f = Fiber.current
f_b = nil
f_c = Fiber.new do
  # Allocate to exercise GC while transferred
  arr = Array.new(200) { |i| "s#{i}" }
  t_log << "c:#{arr.length}"
  :from_c
end
f_b = Fiber.new do
  r = f_c.transfer
  t_log << "b_got:#{r}"
  root_f.transfer(:b_done)
end
begin
  tr = f_b.transfer
  t_log << "root_got:#{tr}"
  raise "root-err"
rescue RuntimeError => e
  t_log << "root_rescued:#{e.message}"
end

# Resumed fiber transfers to child; child terminates back to resumed fiber
f_d = Fiber.new do
  Array.new(100) { |i| "d#{i}" }.length
  :from_d
end
f_e = Fiber.new do
  begin
    r = f_d.transfer
    t_log << "e_got:#{r}"
    raise "e-err"
  rescue RuntimeError => e
    t_log << "e_rescued:#{e.message}"
  end
  :e_done
end
t_log << "e_res:#{f_e.resume}"
puts "transfer: #{t_log.join(',')}"

# 7. Rapid file closes + active pipe I/O + closing blocked pipe from another thread
# Plain file closes while other threads are parked on pipe reads
r_keep, w_keep = IO.pipe
io_keep = Thread.new { r_keep.read(4) }
until io_keep.stop?
  Thread.pass
end

# Open & close plain files rapidly while another thread is blocked on I/O
20.times do
  f = File.open(__FILE__, "r")
  f.read(1)
  f.close
end

# Close a pipe being actively read by another thread to wake the reader with IOError
r_close, w_close = IO.pipe
close_err = nil
io_closer_target = Thread.new do
  begin
    r_close.read(1)
  rescue IOError
    close_err = :ioerror
  end
end
until io_closer_target.stop?
  Thread.pass
end
r_close.close
io_closer_target.join
w_close.close

# Finish the kept pipe and also reuse a fresh pipe to verify fd re-registration
w_keep.write("ping")
keep_data = io_keep.value
r_keep.close
w_keep.close

r2, w2 = IO.pipe
io_reuse = Thread.new { r2.read(4) }
until io_reuse.stop?
  Thread.pass
end
w2.write("pong")
reuse_data = io_reuse.value
r2.close
w2.close

puts "ev_io: close_err=#{close_err} keep=#{keep_data} reuse=#{reuse_data}"
