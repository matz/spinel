# Preserving earlier buffered output when flushing before a nonblocking write
# or explicit flush times out with IO::TimeoutError, plus close on EPIPE,
# close_write flushing preserved output, and named FIFO draining under GC.
require "io/nonblock"
require "socket"
require "tmpdir"

def fill_pipe(w)
  chunk = "x" * 4096
  total = 0
  loop do
    n = w.write_nonblock(chunk, exception: false)
    break if n == :wait_writable
    total += n
  end
  total
end

def run_case(trigger, recover)
  r, w = IO.pipe
  w.nonblock = false
  io = IO.for_fd(w.fileno, "w", autoclose: false)
  io.sync = false
  io.write("a")
  w.nonblock = true
  filled = fill_pipe(w)
  io.timeout = 0.05
  err = begin
    if trigger == :write
      io.write("b" * 16384)
    else
      io.flush
    end
    nil
  rescue IO::TimeoutError
    :timeout
  end
  got_fill = r.read(filled)
  io.flush if recover == :flush
  io.close
  w.close
  tail = r.read
  r.close
  p [trigger, recover, err, got_fill.bytesize == filled, tail]
end

run_case(:write, :flush)
run_case(:write, :close)
run_case(:flush, :flush)
run_case(:flush, :close)

# close on EPIPE still closes the handle so closed? is true and a second close succeeds
r, w = IO.pipe
w.nonblock = false
io = IO.for_fd(w.fileno, "w", autoclose: false)
io.sync = false
io.write("a")
w.nonblock = true
fill_pipe(w)
io.timeout = 0.05
e0 = begin
  io.flush
  nil
rescue IO::TimeoutError
  :timeout
end
r.close
e1 = begin
  io.close
  :ok
rescue Errno::EPIPE
  :epipe
end
c1 = io.closed?
e2 = begin
  io.close
  :ok
rescue StandardError => e
  e.class
end
c2 = io.closed?
w.close
p [:epipe_close, e0, e1, c1, e2, c2]

# close_write flushes preserved wbuf output before closing
r, w = IO.pipe
w.nonblock = false
io = IO.for_fd(w.fileno, "w", autoclose: false)
io.sync = false
io.write("HELLO")
w.nonblock = true
filled = fill_pipe(w)
io.timeout = 0.05
e0 = begin
  io.write("b" * 16384)
  nil
rescue IO::TimeoutError
  :timeout
end
got_fill = r.read(filled)
io.close_write
cw_closed = io.closed?
w.close
tail = r.read
r.close
p [:close_write, e0, got_fill.bytesize == filled, cw_closed, tail]

# Named FIFO: draining wbuf across a second timeout (GC active inside sp_io_fifo_send) and flush
fifo_path = File.join(Dir.tmpdir, "sp_io_flush_fifo_#{Process.pid}_#{rand(1_000_000)}")
File.mkfifo(fifo_path)
begin
  rd = File.open(fifo_path, File::RDONLY | File::NONBLOCK)
  wr = File.open(fifo_path, File::WRONLY | File::NONBLOCK)
  wr.nonblock = false
  io = IO.for_fd(wr.fileno, "w", autoclose: false)
  io.sync = false
  io.write("FIFO_OK")
  wr.nonblock = true
  filled = fill_pipe(wr)
  io.timeout = 0.05
  f1 = begin
    io.flush
    nil
  rescue IO::TimeoutError
    :timeout
  end
  f2 = begin
    io.flush
    nil
  rescue IO::TimeoutError
    :timeout
  end
  rd.nonblock = false
  got_fill = rd.read(filled)
  io.flush
  io.close
  wr.close
  tail = rd.read
  rd.close
  p [:fifo_flush, f1, f2, got_fill.bytesize == filled, tail]
ensure
  File.unlink(fifo_path) if File.exist?(fifo_path)
end

# Full pipe WITHOUT timeout: earlier buffered bytes stay intact when a reader
# thread drains the pipe while write or flush waits for writable space.
[:write, :flush].each do |trigger|
  r, w = IO.pipe
  w.nonblock = false
  io = IO.for_fd(w.fileno, "w", autoclose: false)
  io.sync = false
  io.write("a")
  w.nonblock = true
  filled = fill_pipe(w)
  payload = "b" * 16384
  drainer = Thread.new do
    sleep 0.05
    got = 0
    buf = +""
    while (s = r.read(4096))
      buf << s
      got += s.bytesize
    end
    buf
  end
  if trigger == :write
    io.write(payload)
  else
    io.flush
  end
  io.close
  w.close
  all = drainer.value
  r.close
  tail = all.byteslice(filled, all.bytesize - filled)
  want = trigger == :write ? ("a" + payload) : "a"
  p [:no_timeout, trigger, tail == want]
end

# Switching sync = true after buffering flushes earlier bytes in order.
r, w = IO.pipe
w.nonblock = false
io = IO.for_fd(w.fileno, "w", autoclose: false)
io.sync = false
io.write("ab")
io.sync = true
io.write("cd")
io.close
w.close
p [:sync_order, r.read]
r.close

# Concurrent write while a flush of retained output is parked on a full pipe
# must not overtake the retained bytes ("a" before "b", never "ba").
all_ordered = true
6.times do
  r, w = IO.pipe
  w.nonblock = false
  io = IO.for_fd(w.fileno, "w", autoclose: false)
  io.sync = false
  io.write("a")
  w.nonblock = true
  filled = fill_pipe(w)
  io.timeout = 0.05
  begin
    io.flush
  rescue IO::TimeoutError
  end
  io.timeout = nil
  flusher = Thread.new { io.flush }
  sleep 0.02
  writer = Thread.new { io.write("b") }
  sleep 0.02
  got_fill = r.read(filled)
  flusher.join
  writer.join
  io.close
  w.close
  tail = r.read
  r.close
  all_ordered &&= (got_fill.bytesize == filled && tail == "ab")
end
p [:concurrent_order, all_ordered]

# reopen(path, "w") flushes retained wbuf output first, and preserves it on timeout.
reopen_path = File.join(Dir.tmpdir, "sp_io_reopen_#{Process.pid}_#{rand(1_000_000)}")
begin
  r, w = IO.pipe
  w.nonblock = false
  d = w.dup
  d.autoclose = false
  io = IO.for_fd(d.fileno, "w")
  io.sync = false
  io.write("REOPEN_PATH")
  w.nonblock = true
  filled = fill_pipe(w)
  io.timeout = 0.05
  e0 = begin
    io.flush
    nil
  rescue IO::TimeoutError
    :timeout
  end
  e1 = begin
    io.reopen(reopen_path, "w")
    :ok
  rescue IO::TimeoutError
    :timeout
  end
  got_fill = r.read(filled)
  io.reopen(reopen_path, "w")
  io.write("NEW")
  io.close
  w.close
  tail = r.read
  r.close
  p [:reopen_path, e0, e1, got_fill.bytesize == filled, tail, File.read(reopen_path)]
ensure
  File.unlink(reopen_path) if File.exist?(reopen_path)
end

# reopen(other_io) flushes retained wbuf output first, and preserves it on timeout.
r, w = IO.pipe
r2, w2 = IO.pipe
w.nonblock = false
d = w.dup
d.autoclose = false
io = IO.for_fd(d.fileno, "w")
io.sync = false
io.write("REOPEN_IO")
w.nonblock = true
filled = fill_pipe(w)
io.timeout = 0.05
e0 = begin
  io.flush
  nil
rescue IO::TimeoutError
  :timeout
end
e1 = begin
  io.reopen(w2)
  :ok
rescue IO::TimeoutError
  :timeout
end
got_fill = r.read(filled)
io.reopen(w2)
io.write("OTHER")
io.close
w.close
w2.close
tail = r.read
tail2 = r2.read
r.close
r2.close
p [:reopen_io, e0, e1, got_fill.bytesize == filled, tail, tail2]

# Fork while another thread owns a parked flush: child must clear orphaned
# wflush_owner so child flush and write do not hang once the pipe drains.
r, w = IO.pipe
w.nonblock = false
io = IO.for_fd(w.fileno, "w", autoclose: false)
io.sync = false
io.write("P")
w.nonblock = true
filled = fill_pipe(w)
io.timeout = 0.05
begin
  io.flush
rescue IO::TimeoutError
end
io.timeout = nil
flusher = Thread.new { io.flush }
sleep 0.03
ready_r, ready_w = IO.pipe
go_r, go_w = IO.pipe
pid = fork do
  ready_r.close
  go_w.close
  r.close
  ready_w.write("1")
  ready_w.close
  go_r.read(1)
  go_r.close
  io.timeout = 2.0
  io.flush
  io.write("C")
  io.flush
  exit!(0)
end
ready_w.close
go_r.close
ready_r.read(1)
ready_r.close
got_fill = r.read(filled)
flusher.join(5)
go_w.write("1")
go_w.close
_, st = Process.waitpid2(pid)
io.close
w.close
tail = r.read
r.close
p [:fork_wflush, st.exitstatus, got_fill.bytesize == filled, tail.include?("P") && tail.include?("C")]

# Concurrent small non-sync write while reopen(other) is parked flushing other
# must not lose the accepted write.
r1, w1 = IO.pipe
r2, w2 = IO.pipe
w1.nonblock = false
d1 = w1.dup
d1.autoclose = false
io = IO.for_fd(d1.fileno, "w")
io.sync = false
w2.nonblock = false
d2 = w2.dup
d2.autoclose = false
other = IO.for_fd(d2.fileno, "w")
other.sync = false
other.write("O")
w2.nonblock = true
filled2 = fill_pipe(w2)
other.timeout = 0.05
begin
  other.flush
rescue IO::TimeoutError
end
other.timeout = nil
t_reopen = Thread.new { io.reopen(other) }
sleep 0.03
t_write = Thread.new { io.write("K") }
sleep 0.03
got_fill2 = r2.read(filled2)
t_reopen.join(5)
t_write.join(5)
io.close
other.close
w1.close
w2.close
t1 = r1.read
t2 = r2.read
r1.close
r2.close
p [:reopen_io_concurrent_write, got_fill2.bytesize == filled2, (t1 + t2).include?("K"), t2.include?("O")]

# Concurrent small non-sync write while reopen(fifo, "w") is parked waiting for
# a FIFO reader must not lose the accepted write.
fifo_reopen = File.join(Dir.tmpdir, "sp_io_reopen_fifo_#{Process.pid}_#{rand(1_000_000)}")
File.mkfifo(fifo_reopen)
begin
  r1, w1 = IO.pipe
  w1.nonblock = false
  d1 = w1.dup
  d1.autoclose = false
  io = IO.for_fd(d1.fileno, "w")
  io.sync = false
  t_reopen = Thread.new { io.reopen(fifo_reopen, "w") }
  sleep 0.03
  t_write = Thread.new { io.write("F") }
  sleep 0.03
  rd = File.open(fifo_reopen, File::RDONLY | File::NONBLOCK)
  rd.nonblock = false
  t_reopen.join(5)
  t_write.join(5)
  io.close
  w1.close
  t1 = r1.read
  t2 = rd.read
  r1.close
  rd.close
  p [:reopen_fifo_concurrent_write, (t1 + t2) == "F"]
ensure
  File.unlink(fifo_reopen) if File.exist?(fifo_reopen)
end

# Concurrent close while another thread is parked flushing retained output
# preserves the buffered bytes when the reader drains the pipe.
r, w = IO.pipe
w.nonblock = false
io = IO.for_fd(w.fileno, "w", autoclose: false)
io.sync = false
io.write("CLOSE_OK")
w.nonblock = true
filled = fill_pipe(w)
io.timeout = 0.05
begin
  io.flush
rescue IO::TimeoutError
end
io.timeout = nil
t_flush = Thread.new do
  begin
    io.flush
    :flushed
  rescue IOError
    :closed_err
  end
end
sleep 0.03
t_close = Thread.new { io.close; :closed }
sleep 0.03
got_fill = r.read(filled)
t_close.join(5)
t_flush.join(5)
w.close
tail = r.read
r.close
p [:concurrent_close_flush, got_fill.bytesize == filled, t_close.value, io.closed?, tail]

# Concurrent a.reopen(b) and b.reopen(a) on regular files and buffered pipes
# finish within the join timeout when both handles acquire flush ownership
# in pointer order.
reopen_a = File.join(Dir.tmpdir, "sp_io_reopen_abba_a_#{Process.pid}_#{rand(1_000_000)}")
reopen_b = File.join(Dir.tmpdir, "sp_io_reopen_abba_b_#{Process.pid}_#{rand(1_000_000)}")
begin
  fa = File.open(reopen_a, "w")
  fb = File.open(reopen_b, "w")
  fa.sync = false
  fb.sync = false
  t1 = Thread.new { 50.times { fa.reopen(fb) } }
  t2 = Thread.new { 50.times { fb.reopen(fa) } }
  ok1 = !t1.join(5).nil?
  ok2 = !t2.join(5).nil?
  fa.close
  fb.close
  p [:reopen_abba_files, ok1, ok2]
ensure
  File.unlink(reopen_a) if File.exist?(reopen_a)
  File.unlink(reopen_b) if File.exist?(reopen_b)
end

r1, w1 = IO.pipe
r2, w2 = IO.pipe
w1.nonblock = false
w2.nonblock = false
d1 = w1.dup
d2 = w2.dup
d1.autoclose = false
d2.autoclose = false
pa = IO.for_fd(d1.fileno, "w")
pb = IO.for_fd(d2.fileno, "w")
pa.sync = false
pb.sync = false
t1 = Thread.new { 50.times { pa.reopen(pb) } }
t2 = Thread.new { 50.times { pb.reopen(pa) } }
ok1 = !t1.join(5).nil?
ok2 = !t2.join(5).nil?
pa.close
pb.close
w1.close
w2.close
r1.close
r2.close
p [:reopen_abba_pipes, ok1, ok2]

# IO#dup drains retained wbuf via scheduler, honoring timeout and preserving bytes.
r, w = IO.pipe
w.nonblock = false
io = IO.for_fd(w.fileno, "w", autoclose: false)
io.sync = false
io.write("DUP_OK")
w.nonblock = true
filled = fill_pipe(w)
io.timeout = 0.05
e0 = begin
  io.flush
  nil
rescue IO::TimeoutError
  :timeout
end
e1 = begin
  d = io.dup
  d.close
  :ok
rescue IO::TimeoutError
  :timeout
end
io.timeout = nil
drainer = Thread.new do
  sleep 0.03
  r.read(filled)
end
d2 = io.dup
got_fill = drainer.value
d2.write("2")
d2.close
io.close
w.close
tail = r.read
r.close
p [:dup_wbuf, e0, e1, got_fill.bytesize == filled, tail]

# Reopen on a read-write handle while a reader thread is parked in read
# must not deadlock against the concurrent reader.
rplus_file = File.join(Dir.tmpdir, "sp_io_rplus_file_#{Process.pid}_#{rand(1_000_000)}")
begin
  File.write(rplus_file, "HELLO_RPLUS")
  s1, s2 = UNIXSocket.pair
  reader = Thread.new do
    begin
      s1.read(5)
    rescue IOError, SystemCallError
      :ioerror
    end
  end
  sleep 0.03
  s1.reopen(rplus_file, "r+")
  begin
    s2.write("12345")
  rescue Errno::EPIPE, IOError
  end
  ok = !reader.join(2).nil?
  val = ok ? reader.value : nil
  s1.close
  s2.close
  p [:rplus_read_reopen, ok, !val.nil?]
ensure
  File.unlink(rplus_file) if File.exist?(rplus_file)
end

# Concurrent buffered stdio writes and same-mode append reopens must not drop
# accepted writes when reopen purges/rebinds the stream.
ser_a = File.join(Dir.tmpdir, "sp_io_ser_a_#{Process.pid}_#{rand(1_000_000)}")
ser_b = File.join(Dir.tmpdir, "sp_io_ser_b_#{Process.pid}_#{rand(1_000_000)}")
begin
  File.write(ser_a, "")
  File.write(ser_b, "")
  io = File.open(ser_a, "a")
  io.sync = false
  done = false
  reopens = 0
  reopener = Thread.new do
    until done
      io.reopen(reopens.even? ? ser_b : ser_a, "a")
      reopens += 1
    end
  end
  before = 0
  200.times do |i|
    before = reopens if i == 50
    Thread.pass until reopens > before || i != 150   # a reopen between two writes
    io.write("W#{i}\n")
  end
  done = true
  reopener.join(5)
  io.close
  lines = (File.read(ser_a) + File.read(ser_b)).lines.map(&:strip)
  want = (0...200).map { |i| "W#{i}" }
  p [:reopen_stdio_write_serial, lines.sort == want.sort]
ensure
  File.unlink(ser_a) if File.exist?(ser_a)
  File.unlink(ser_b) if File.exist?(ser_b)
end

# Same-fiber re-entrant buffered write from a signal trap while io.flush is
# parked draining retained output must not spin waiting on its own wflush_owner.
r, w = IO.pipe
ready_r, ready_w = IO.pipe
trapped_r, trapped_w = IO.pipe
pid = fork do
  r.close
  ready_r.close
  trapped_r.close
  w.nonblock = false
  io = IO.for_fd(w.fileno, "w", autoclose: false)
  io.sync = false
  io.write("a")
  w.nonblock = true
  filled = fill_pipe(w)
  io.timeout = 0.05
  begin
    io.flush
  rescue IO::TimeoutError
  end
  w.nonblock = false
  io.timeout = nil
  Signal.trap("USR1") do
    io.write("TRAP")
    trapped_w.write("1")
  end
  ready_w.write("#{filled}\n")
  ready_w.close
  io.flush
  io.close
  w.close
  trapped_w.close
  exit!(0)
end
ready_w.close
trapped_w.close
w.close
filled = ready_r.gets.to_i
ready_r.close
sleep 0.03
Process.kill("USR1", pid)
trapped = (trapped_r.read(1) == "1")
trapped_r.close
got_fill = r.read(filled)
_, st = Process.waitpid2(pid)
tail = r.read
r.close
p [:signal_reentrant_write, st.exitstatus, trapped, got_fill.bytesize == filled, tail]

# Racing buffered writes against close on a full pipe must not lose any
# accepted write once the reader drains the pipe.
all_race_ok = true
16.times do |iter|
  r, w = IO.pipe
  w.nonblock = false
  io = IO.for_fd(w.fileno, "w", autoclose: false)
  io.sync = false
  w.nonblock = true
  filled = fill_pipe(w)
  w.nonblock = false if iter.even?
  accepted = +""
  go = false
  writer = Thread.new do
    Thread.pass until go
    20.times do |j|
      chunk = "W#{j};"
      begin
        n = io.write(chunk)
        accepted << chunk.byteslice(0, n)
      rescue IOError
        break
      end
    end
  end
  closer = Thread.new do
    Thread.pass until go
    sleep 0.001 if (iter % 4) == 1
    io.close
  end
  drainer = Thread.new do
    sleep 0.02
    buf = +""
    while (s = r.read(4096))
      buf << s
    end
    buf
  end
  go = true
  ok_w = !writer.join(5).nil?
  ok_c = !closer.join(5).nil?
  w.close
  all = drainer.value
  r.close
  tail = all.byteslice(filled, all.bytesize - filled)
  all_race_ok &&= (ok_w && ok_c && tail == accepted)
end
p [:race_write_close_full_pipe, all_race_ok]

# $stdout assigned to a separate IO with retained wbuf drains before child
# launch (system, IO.popen, backtick).
[:system, :popen, :backtick].each do |kind|
  r, w = IO.pipe
  w.nonblock = false
  io = IO.for_fd(w.fileno, "w", autoclose: false)
  io.sync = false
  io.write("PRE_")
  w.nonblock = true
  filled = fill_pipe(w)
  io.timeout = 0.05
  begin
    io.flush
  rescue IO::TimeoutError
  end
  io.timeout = nil
  old_stdout = $stdout
  $stdout = io
  drainer = Thread.new do
    sleep 0.02
    buf = +""
    while (s = r.read(4096))
      buf << s
    end
    buf
  end
  out_child = nil
  begin
    case kind
    when :system
      system("printf POST", out: w)
    when :popen
      IO.popen(["sh", "-c", "printf CHILD"], "r") { |p_io| out_child = p_io.read }
      w.write("POST")
    when :backtick
      out_child = `printf CHILD`
      w.write("POST")
    end
  ensure
    $stdout = old_stdout
  end
  io.close
  w.close
  all = drainer.value
  r.close
  tail = all.byteslice(filled, all.bytesize - filled)
  p [:stdout_child_flush, kind, tail, out_child]
end

# Thread#raise delivered while parked draining $stdout before child launch
# propagates out of system, spawn, IO.popen, and backtick.
[:system, :spawn, :popen, :backtick].each do |kind|
  r, w = IO.pipe
  w.nonblock = false
  io = IO.for_fd(w.fileno, "w", autoclose: false)
  io.sync = false
  io.write("PRE_")
  w.nonblock = true
  filled = fill_pipe(w)
  io.timeout = 0.05
  begin
    io.flush
  rescue IO::TimeoutError
  end
  io.timeout = nil
  w.nonblock = false
  old_stdout = $stdout
  $stdout = io
  t = Thread.new do
    begin
      case kind
      when :system
        system("true")
      when :spawn
        pid = spawn("true")
        Process.waitpid(pid)
      when :popen
        IO.popen("true") { |p_io| p_io.read }
      when :backtick
        `true`
      end
      :finished
    rescue => e
      [e.class.name, e.message]
    end
  end
  sleep 0.05
  t.raise(RuntimeError, "abort_sys")
  res = t.value
  $stdout = old_stdout
  r.close
  begin
    io.close
  rescue IOError, SystemCallError
  end
  begin
    w.close
  rescue IOError, SystemCallError
  end
  p [:stdout_child_raise, kind, res]
end
