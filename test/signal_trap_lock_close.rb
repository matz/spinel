require "tmpdir"

# 1. Closing a File inside a Signal.trap while blocked in File#flock or
#    IO#fcntl(F_SETLKW) raises instead of retrying a stale or reused fd.
# 2. A trapped signal delivered right as a single-threaded blocking flock or
#    FIFO open begins runs the trap instead of deadlocking.
# 3. Single-threaded F_SETLKW with Signal.trap preserves kernel EDEADLK
#    deadlock detection and runs recursive traps on the normal guarded stack.
# 4. Single-threaded FIFO open with Signal.trap completes when the writer
#    connects, before the writer sends any bytes.
dir = File.join(Dir.tmpdir, "spinel_sig_lock_close_#{Process.pid}")
Dir.mkdir(dir)
p1 = File.join(dir, "a.lock")
p2 = File.join(dir, "b.lock")
fifo = File.join(dir, "fifo")
File.write(p1, "")
File.write(p2, "")
File.mkfifo(fifo)

# --- 1a. Trap closes File during blocked File#flock ---
hr, hw = IO.pipe
holder = fork do
  hr.close
  File.open(p1, "r+") do |f|
    f.flock(File::LOCK_EX)
    hw.write("h")
    hw.close
    sleep 5
  end
  exit! 0
end
hw.close
hr.read(1)
hr.close

waiter = File.open(p1, "r+")
reused = nil
Signal.trap(:USR1) do
  begin
    waiter.close
  ensure
    reused = File.open(p2, "r+")
  end
end
pid = Process.pid
go_r, go_w = IO.pipe
killer = fork do
  go_w.close
  go_r.read(1)
  go_r.close
  sleep 0.05
  Process.kill(:USR1, pid)
  exit! 0
end
go_r.close
flock_err = begin
  go_w.write("x")
  go_w.close
  waiter.flock(File::LOCK_EX)
  nil
rescue => e
  e
ensure
  go_w.close unless go_w.closed?
end
Process.kill(:TERM, holder) rescue nil
Process.wait(holder)
Process.wait(killer)
probe = File.open(p2, "r+")
p2_free = probe.flock(File::LOCK_EX | File::LOCK_NB) == 0
probe.close
reused&.close
p [:flock_close, flock_err.is_a?(IOError) || flock_err.is_a?(ThreadError), waiter.closed?, p2_free, !reused.nil?]

# --- 1b. Trap closes File during blocked IO#fcntl(F_SETLKW) ---
MAC = RUBY_PLATFORM.include?("darwin")
FREEBSD = RUBY_PLATFORM.include?("freebsd")
BSD_FLOCK = MAC || RUBY_PLATFORM.include?("openbsd") || RUBY_PLATFORM.include?("netbsd")
SETLK = FREEBSD ? 12 : (BSD_FLOCK ? 8 : 6)
SETLKW = FREEBSD ? 13 : (BSD_FLOCK ? 9 : 7)
LOCK = if FREEBSD
  [0, 0, 0, 3, 0, 0].pack("q2ls2l")
elsif BSD_FLOCK
  [0, 0, 0, 3, 0].pack("q2ls2")
else
  [1, 0, 0, 0, 0].pack("s2x4q2lx4")
end

hr, hw = IO.pipe
holder = fork do
  hr.close
  File.open(p1, "r+") do |f|
    f.fcntl(SETLKW, LOCK.dup)
    hw.write("h")
    hw.close
    sleep 5
  end
  exit! 0
end
hw.close
hr.read(1)
hr.close

waiter = File.open(p1, "r+")
reused = nil
Signal.trap(:USR1) do
  begin
    waiter.close
  ensure
    reused = File.open(p2, "r+")
  end
end
go_r, go_w = IO.pipe
killer = fork do
  go_w.close
  go_r.read(1)
  go_r.close
  sleep 0.05
  Process.kill(:USR1, pid)
  exit! 0
end
go_r.close
fcntl_err = begin
  go_w.write("x")
  go_w.close
  waiter.fcntl(SETLKW, LOCK.dup)
  nil
rescue => e
  e
ensure
  go_w.close unless go_w.closed?
end
Process.kill(:TERM, holder) rescue nil
Process.wait(holder)
Process.wait(killer)
# Check p2 lock from a child process because POSIX record locks are per-process.
pr_r, pr_w = IO.pipe
prober = fork do
  pr_r.close
  free = begin
    File.open(p2, "r+") { |pf| pf.fcntl(SETLK, LOCK.dup) == 0 }
  rescue Errno::EACCES, Errno::EAGAIN
    false
  end
  pr_w.write(free ? "1" : "0")
  pr_w.close
  exit! 0
end
pr_w.close
p2_fcntl_free = (pr_r.read(1) == "1")
pr_r.close
Process.wait(prober)
reused&.close
p [:fcntl_close, fcntl_err.is_a?(IOError) || fcntl_err.is_a?(ThreadError), waiter.closed?, p2_fcntl_free, !reused.nil?]

# --- 2a. Signal delivered immediately as blocked File#flock starts ---
flock_gap_ok = true
5.times do
  rel_r, rel_w = IO.pipe
  hr, hw = IO.pipe
  holder = fork do
    hr.close
    rel_w.close
    File.open(p1, "r+") do |f|
      f.flock(File::LOCK_EX)
      hw.write("h")
      hw.close
      rel_r.read(1)
      rel_r.close
    end
    exit! 0
  end
  hw.close
  rel_r.close
  hr.read(1)
  hr.close

  Signal.trap(:USR1) do
    unless rel_w.closed?
      rel_w.write("u")
      rel_w.close
    end
  end
  go_r, go_w = IO.pipe
  killer = fork do
    go_w.close
    rel_w.close
    go_r.read(1)
    go_r.close
    Process.kill(:USR1, pid)
    exit! 0
  end
  go_r.close
  File.open(p1, "r+") do |f|
    go_w.write("x")
    go_w.close
    flock_gap_ok &&= (f.flock(File::LOCK_EX) == 0)
  end
  rel_w.close unless rel_w.closed?
  Process.wait(killer)
  Process.wait(holder)
end
p [:flock_gap, flock_gap_ok]

# --- 2b. Signal delivered immediately as blocked FIFO open starts ---
fifo_gap_ok = true
5.times do
  rel_r, rel_w = IO.pipe
  go_r, go_w = IO.pipe
  peer = fork do
    go_w.close
    rel_w.close
    deadline = Process.clock_gettime(Process::CLOCK_MONOTONIC) + 5.0
    rem = deadline - Process.clock_gettime(Process::CLOCK_MONOTONIC)
    exit!(1) unless rem > 0 && IO.select([go_r], nil, nil, rem)
    exit!(1) unless go_r.read(1) == "x"
    go_r.close
    Process.kill(:USR1, pid)
    rem = deadline - Process.clock_gettime(Process::CLOCK_MONOTONIC)
    exit!(1) unless rem > 0 && IO.select([rel_r], nil, nil, rem)
    exit!(1) unless rel_r.read(1) == "w"
    rel_r.close
    wf = nil
    while Process.clock_gettime(Process::CLOCK_MONOTONIC) < deadline
      begin
        wf = File.open(fifo, File::WRONLY | File::NONBLOCK)
        break
      rescue Errno::ENXIO
        sleep 0.01
      end
    end
    exit!(1) unless wf
    wf.write("ok")
    wf.close
    exit! 0
  end
  go_r.close
  rel_r.close
  Signal.trap(:USR1) do
    unless rel_w.closed?
      rel_w.write("w")
      rel_w.close
    end
  end
  go_w.write("x")
  go_w.close
  fifo_gap_ok &&= (File.read(fifo) == "ok")
  rel_w.close unless rel_w.closed?
  Process.wait(peer)
end
p [:fifo_gap, fifo_gap_ok]

# --- 3. Two-process F_SETLKW deadlock detection with Signal.trap installed ---
Signal.trap(:USR1) { }
ready_r, ready_w = IO.pipe
res_r, res_w = IO.pipe
f1 = File.open(p1, "r+")
f2 = File.open(p2, "r+")
f1.fcntl(SETLKW, LOCK.dup)
dl_child = fork do
  ready_r.close
  res_r.close
  f1.close
  f2.close
  Signal.trap(:USR1) { }
  c1 = File.open(p1, "r+")
  c2 = File.open(p2, "r+")
  c2.fcntl(SETLKW, LOCK.dup)
  ready_w.write("r")
  ready_w.close
  tag = begin
    c1.fcntl(SETLKW, LOCK.dup)
    "O"
  rescue Errno::EDEADLK
    "D"
  rescue
    "E"
  end
  c1.close
  c2.close
  res_w.write(tag)
  res_w.close
  exit! 0
end
ready_w.close
res_w.close
ready_r.read(1)
ready_r.close
sleep 0.05
parent_dl = begin
  f2.fcntl(SETLKW, LOCK.dup)
  false
rescue Errno::EDEADLK
  true
end
f1.close
f2.close
child_tag = res_r.read(1)
res_r.close
Process.wait(dl_child)
p [:fcntl_deadlock, parent_dl || child_tag == "D"]

# --- 4. FIFO writer-connect handshake with Signal.trap installed ---
Signal.trap(:USR1) { }
ack_r, ack_w = IO.pipe
hs_writer = fork do
  ack_w.close
  deadline = Process.clock_gettime(Process::CLOCK_MONOTONIC) + 5.0
  wf = nil
  while Process.clock_gettime(Process::CLOCK_MONOTONIC) < deadline
    begin
      wf = File.open(fifo, File::WRONLY | File::NONBLOCK)
      break
    rescue Errno::ENXIO
      sleep 0.01
    end
  end
  exit!(1) unless wf
  rem = deadline - Process.clock_gettime(Process::CLOCK_MONOTONIC)
  unless rem > 0 && IO.select([ack_r], nil, nil, rem) && ack_r.read(1) == "a"
    wf.close
    exit!(1)
  end
  ack_r.close
  wf.write("handshake")
  wf.close
  exit! 0
end
ack_r.close
hs_data = nil
File.open(fifo, "r") do |rf|
  ack_w.write("a")
  ack_w.close
  hs_data = rf.read
end
ack_w.close unless ack_w.closed?
Process.wait(hs_writer)
p [:fifo_handshake, hs_data == "handshake"]

# --- 5. Recursive trap SystemStackError during blocked IO#fcntl(F_SETLKW) ---
def deep_fcntl(n) = deep_fcntl(n + 1) + 1
hr, hw = IO.pipe
holder = fork do
  hr.close
  File.open(p1, "r+") do |f|
    f.fcntl(SETLKW, LOCK.dup)
    hw.write("h")
    hw.close
    sleep 5
  end
  exit! 0
end
hw.close
hr.read(1)
hr.close

waiter = File.open(p1, "r+")
Signal.trap(:USR1) { deep_fcntl(0) }
go_r, go_w = IO.pipe
killer = fork do
  go_w.close
  go_r.read(1)
  go_r.close
  sleep 0.05
  Process.kill(:USR1, pid)
  exit! 0
end
go_r.close
fcntl_ov = begin
  go_w.write("x")
  go_w.close
  waiter.fcntl(SETLKW, LOCK.dup)
  :unexpected
rescue SystemStackError
  :trap_overflow_ok
ensure
  go_w.close unless go_w.closed?
end
Process.kill(:TERM, holder) rescue nil
Process.wait(holder)
Process.wait(killer)
waiter.close
after_ov = begin
  deep_fcntl(0)
rescue SystemStackError
  :overflow_ok
end
p [:fcntl_trap_overflow, fcntl_ov, after_ov, waiter.closed?]

# --- 6. Two signals in sequence around blocked IO#fcntl(F_SETLKW) ---
fcntl_two_ok = true
5.times do
  rel_r, rel_w = IO.pipe
  hr, hw = IO.pipe
  holder = fork do
    hr.close
    rel_w.close
    File.open(p1, "r+") do |f|
      f.fcntl(SETLKW, LOCK.dup)
      hw.write("h")
      hw.close
      deadline = Process.clock_gettime(Process::CLOCK_MONOTONIC) + 5.0
      rem = deadline - Process.clock_gettime(Process::CLOCK_MONOTONIC)
      if rem > 0 && IO.select([rel_r], nil, nil, rem)
        rel_r.read(1)
      end
      rel_r.close
    end
    exit! 0
  end
  hw.close
  rel_r.close
  hr.read(1)
  hr.close

  ack_r, ack_w = IO.pipe
  go_r, go_w = IO.pipe
  seen = []
  Signal.trap(:USR2, "DEFAULT")
  Signal.trap(:USR1) do
    seen << :u1
    Signal.trap(:USR2) do
      seen << :u2
      unless rel_w.closed?
        rel_w.write("u")
        rel_w.close
      end
    end
    unless ack_w.closed?
      ack_w.write("1")
      ack_w.close
    end
  end
  killer = fork do
    go_w.close
    ack_w.close
    rel_w.close
    deadline = Process.clock_gettime(Process::CLOCK_MONOTONIC) + 5.0
    rem = deadline - Process.clock_gettime(Process::CLOCK_MONOTONIC)
    exit!(1) unless rem > 0 && IO.select([go_r], nil, nil, rem) && go_r.read(1) == "x"
    go_r.close
    Process.kill(:USR1, pid)
    rem = deadline - Process.clock_gettime(Process::CLOCK_MONOTONIC)
    exit!(1) unless rem > 0 && IO.select([ack_r], nil, nil, rem) && ack_r.read(1) == "1"
    ack_r.close
    sleep 0.02
    Process.kill(:USR2, pid)
    exit! 0
  end
  go_r.close
  ack_r.close
  File.open(p1, "r+") do |f|
    go_w.write("x")
    go_w.close
    rc = begin
      f.fcntl(SETLKW, LOCK.dup)
    rescue Errno::EINTR
      retry
    end
    fcntl_two_ok &&= (rc == 0)
  end
  ack_w.close unless ack_w.closed?
  rel_w.close unless rel_w.closed?
  Process.wait(killer)
  Process.wait(holder)
  fcntl_two_ok &&= (seen == [:u1, :u2])
end
p [:fcntl_two_sigs, fcntl_two_ok]

# --- 7. Two signals in sequence around blocked FIFO open ---
fifo_two_ok = true
5.times do
  rel_r, rel_w = IO.pipe
  ack_r, ack_w = IO.pipe
  go_r, go_w = IO.pipe
  seen = []
  Signal.trap(:USR2, "DEFAULT")
  Signal.trap(:USR1) do
    seen << :u1
    Signal.trap(:USR2) do
      seen << :u2
      unless rel_w.closed?
        rel_w.write("w")
        rel_w.close
      end
    end
    unless ack_w.closed?
      ack_w.write("1")
      ack_w.close
    end
  end
  peer = fork do
    go_w.close
    ack_w.close
    rel_w.close
    deadline = Process.clock_gettime(Process::CLOCK_MONOTONIC) + 5.0
    rem = deadline - Process.clock_gettime(Process::CLOCK_MONOTONIC)
    exit!(1) unless rem > 0 && IO.select([go_r], nil, nil, rem) && go_r.read(1) == "x"
    go_r.close
    Process.kill(:USR1, pid)
    rem = deadline - Process.clock_gettime(Process::CLOCK_MONOTONIC)
    exit!(1) unless rem > 0 && IO.select([ack_r], nil, nil, rem) && ack_r.read(1) == "1"
    ack_r.close
    sleep 0.02
    Process.kill(:USR2, pid)
    rem = deadline - Process.clock_gettime(Process::CLOCK_MONOTONIC)
    exit!(1) unless rem > 0 && IO.select([rel_r], nil, nil, rem) && rel_r.read(1) == "w"
    rel_r.close
    wf = nil
    while Process.clock_gettime(Process::CLOCK_MONOTONIC) < deadline
      begin
        wf = File.open(fifo, File::WRONLY | File::NONBLOCK)
        break
      rescue Errno::ENXIO
        sleep 0.01
      end
    end
    exit!(1) unless wf
    wf.write("two")
    wf.close
    exit! 0
  end
  go_r.close
  ack_r.close
  rel_r.close
  go_w.write("x")
  go_w.close
  fifo_two_ok &&= (File.read(fifo) == "two")
  ack_w.close unless ack_w.closed?
  rel_w.close unless rel_w.closed?
  Process.wait(peer)
  fifo_two_ok &&= (seen == [:u1, :u2])
end
p [:fifo_two_sigs, fifo_two_ok]

Signal.trap(:USR1, "DEFAULT")
Signal.trap(:USR2, "DEFAULT")
File.delete(p1, p2, fifo)
Dir.rmdir(dir)
