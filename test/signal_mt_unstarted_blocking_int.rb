require "tmpdir"

# Multi-threaded build with no Thread started yet: sp_sig_thr_arm installs
# sp_sig_c_handler with SA_RESTART | SA_ONSTACK for default SIGINT and SIGTERM.
# Blocking fcntl(F_SETLKW) and FIFO open must still interrupt on default SIGINT
# and SIGTERM, both with no user traps and with an unrelated Signal.trap(:USR1).
Thread.new {} if false

dir = File.join(Dir.tmpdir, "spinel_mt_unstarted_blk_#{Process.pid}")
Dir.mkdir(dir)
lock_path = File.join(dir, "a.lock")
fifo = File.join(dir, "fifo")
File.write(lock_path, "")
File.mkfifo(fifo)

MAC = RUBY_PLATFORM.include?("darwin")
FREEBSD = RUBY_PLATFORM.include?("freebsd")
BSD_FLOCK = MAC || RUBY_PLATFORM.include?("openbsd") || RUBY_PLATFORM.include?("netbsd")
SETLKW = FREEBSD ? 13 : (BSD_FLOCK ? 9 : 7)
LOCK = if FREEBSD
  [0, 0, 0, 3, 0, 0].pack("q2ls2l")
elsif BSD_FLOCK
  [0, 0, 0, 3, 0].pack("q2ls2")
else
  [1, 0, 0, 0, 0].pack("s2x4q2lx4")
end
# A second command that waits: macOS has F_SETLKWTIMEOUT, whose lock is
# followed by a struct timespec.
TIMED = MAC ? 10 : SETLKW
TIMED_LOCK = MAC ? LOCK + [5, 0].pack("q2") : LOCK

def test_fcntl_sig(lock_path, sig, cmd = SETLKW, lock = LOCK)
  hr, hw = IO.pipe
  holder = fork do
    hr.close
    File.open(lock_path, "r+") do |f|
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

  pid = Process.pid
  waiter = File.open(lock_path, "r+")
  go_r, go_w = IO.pipe
  killer = fork do
    go_w.close
    go_r.read(1)
    go_r.close
    sleep 0.05
    Process.kill(sig, pid)
    exit! 0
  end
  go_r.close
  caught = begin
    go_w.write("x")
    go_w.close
    begin
      waiter.fcntl(cmd, lock.dup)
    rescue Errno::EINTR
      retry
    end
    :unexpected
  rescue Interrupt
    :interrupt
  rescue SignalException => e
    [:signal_exception, e.signm]
  ensure
    go_w.close unless go_w.closed?
  end
  waiter.close
  Process.kill(:TERM, holder) rescue nil
  Process.wait(holder)
  Process.wait(killer)
  [caught, waiter.closed?]
end

def test_fifo_sig(fifo, sig)
  pid = Process.pid
  go_r, go_w = IO.pipe
  killer = fork do
    go_w.close
    go_r.read(1)
    go_r.close
    sleep 0.05
    Process.kill(sig, pid)
    exit! 0
  end
  go_r.close
  caught = begin
    go_w.write("x")
    go_w.close
    f = File.open(fifo, "r")
    f.close
    :unexpected
  rescue Interrupt
    :interrupt
  rescue SignalException => e
    [:signal_exception, e.signm]
  ensure
    go_w.close unless go_w.closed?
  end
  Process.wait(killer)
  caught
end

# 1. No user traps installed
p [:fcntl_notrap_int, test_fcntl_sig(lock_path, :INT)]
p [:fcntl_notrap_term, test_fcntl_sig(lock_path, :TERM)]
p [:fcntl_timed_int, test_fcntl_sig(lock_path, :INT, TIMED, TIMED_LOCK)]
p [:fifo_notrap_int, test_fifo_sig(fifo, :INT)]
p [:fifo_notrap_term, test_fifo_sig(fifo, :TERM)]

# 2. Unrelated Signal.trap(:USR1) installed
Signal.trap(:USR1) { }
p [:fcntl_usr1_int, test_fcntl_sig(lock_path, :INT)]
p [:fcntl_usr1_term, test_fcntl_sig(lock_path, :TERM)]
p [:fifo_usr1_int, test_fifo_sig(fifo, :INT)]
p [:fifo_usr1_term, test_fifo_sig(fifo, :TERM)]

Signal.trap(:USR1, "DEFAULT")
File.delete(lock_path, fifo)
Dir.rmdir(dir)
