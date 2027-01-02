# spinel: not-cruby -- CRuby 4.0.10 blocks in GC.start finalizer on a full blocking pipe and duplicates parent wbuf in fork child
# Spinel-specific non-blocking finalizer drain on a full blocking pipe,
# non-duplicating fork child flush with detached parent in-flight output,
# non-deadlocking r+ same-mode reopen against a parked reader,
# and exit-time wbuf drain under concurrent GC sweep.
require "io/nonblock"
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

def make_blocking_full_pipe_retained(w)
  io = IO.for_fd(w.fileno, "w", autoclose: false)
  io.sync = false
  io.write("GC_FIN_KEEP")
  w.nonblock = true
  filled = fill_pipe(w)
  io.timeout = 0.05
  err = begin
    io.flush
    nil
  rescue IO::TimeoutError
    :timeout
  end
  w.nonblock = false
  [err, filled]
end

# 1. Finalizing a handle with retained wbuf on a full blocking pipe must not
#    block in write(2) during GC.start.
r, w = IO.pipe
w.nonblock = false
err, filled = make_blocking_full_pipe_retained(w)
# Allocate a few objects to clear stack registers and trigger finalization.
200.times { "z" * 128 }
3.times { GC.start }
got = r.read(filled)
w.close
r.close
p [:gc_fin_blocking_pipe, err, got.bytesize == filled]

# 2. Fork child with parent's detached in-flight flush: without a timeout, the
#    child's io.flush returns immediately while the pipe is still full, and
#    after the parent drains and finishes, the child writes "C" with no
#    duplicate parent bytes ("PC").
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
sleep 0.04
c2p_r, c2p_w = IO.pipe
p2c_r, p2c_w = IO.pipe
pid = fork do
  c2p_r.close
  p2c_w.close
  r.close
  io.flush
  c2p_w.write("ok\n")
  c2p_w.flush
  p2c_r.read(1)
  io.write("C")
  io.flush
  c2p_w.close
  p2c_r.close
  exit!(0)
end
c2p_w.close
p2c_r.close
child_msg = c2p_r.gets.strip
c2p_r.close
got_fill = r.read(filled)
flusher.join(5)
p2c_w.write("1")
p2c_w.close
_, st = Process.waitpid2(pid)
io.close
w.close
tail = r.read
r.close
p [:fork_detached_no_timeout, st.exitstatus, child_msg, got_fill.bytesize == filled, tail]

#    With a timeout in the child, and a child that exits before the parent
#    drains the pipe: the child's io.flush has nothing of its own to send and
#    does not time out (CRuby's sends the parent's bytes too, and does), and
#    the parent's bytes arrive once when the pipe drains.
r, w = IO.pipe
w.nonblock = false
io = IO.for_fd(w.fileno, "w", autoclose: false)
io.sync = false
io.write("P_DETACHED")
w.nonblock = true
filled = fill_pipe(w)
io.timeout = 0.05
begin
  io.flush
rescue IO::TimeoutError
end
io.timeout = nil
flusher = Thread.new { io.flush }
sleep 0.04
pid = fork do
  r.close
  io.timeout = 0.1
  code = 0
  begin
    io.flush
  rescue IO::TimeoutError
    code = 3
  end
  exit!(code)
end
_, st = Process.waitpid2(pid)
got_fill = r.read(filled)
flusher.join(5)
io.close
w.close
tail = r.read
r.close
p [:fork_detached_inflight, st.exitstatus, got_fill.bytesize == filled, tail]

# 3. Exit-time wbuf drain after concurrent GC sweep activity completes cleanly.
pid = fork do
  t = Thread.new do
    50.times { Array.new(200) { "a" * 64 } }
  end
  pr, pw = IO.pipe
  pw.nonblock = false
  err2, _ = make_blocking_full_pipe_retained(pw)
  GC.start
  t.join
  pw.close
  pr.close
  exit(err2 == :timeout ? 0 : 1)
end
_, st = Process.waitpid2(pid)
p [:exit_drain_sweep, st.exitstatus == 0]

# 4. Same-mode reopen on an r+ handle completes BEFORE any write unblocks a
#    concurrent reader thread parked in read (proving reopen does not wait
#    on reader f->uses).
rplus_fifo = File.join(Dir.tmpdir, "sp_io_rplus_nb_fifo_#{Process.pid}_#{rand(1_000_000)}")
rplus_file = File.join(Dir.tmpdir, "sp_io_rplus_nb_file_#{Process.pid}_#{rand(1_000_000)}")
File.mkfifo(rplus_fifo)
begin
  File.write(rplus_file, "HELLO_RPLUS")
  io = File.open(rplus_fifo, File::RDWR | File::NONBLOCK)
  io.nonblock = false
  wf = File.open(rplus_fifo, File::WRONLY | File::NONBLOCK)
  wf.sync = true
  reader = Thread.new do
    begin
      io.read(5)
    rescue IOError
      :ioerror
    end
  end
  sleep 0.03
  io.reopen(rplus_file, "r+")
  begin
    wf.write("12345")
  rescue Errno::EPIPE, IOError
  end
  ok = !reader.join(2).nil?
  begin
    wf.close
  rescue Errno::EPIPE, IOError
  end
  io.close
  p [:rplus_reopen_before_unblock, ok]
ensure
  File.unlink(rplus_fifo) if File.exist?(rplus_fifo)
  File.unlink(rplus_file) if File.exist?(rplus_file)
end

# 5. Concurrent buffered write and close on a blocking pipe never drops an
#    accepted byte (including under opaque-FILE wbuf buffering).
ok_close_race = true
20.times do
  r, w = IO.pipe
  w.nonblock = false
  io = IO.for_fd(w.fileno, "w", autoclose: false)
  io.sync = false
  reader = Thread.new { r.read }
  accepted = 0
  writer = Thread.new do
    loop { accepted += io.write("a") }   # until the close
  rescue IOError
    :closed
  end
  closer = Thread.new do
    Thread.pass until accepted > 20
    io.close
  end
  writer.join(5)
  closer.join(5)
  w.close
  got = reader.value
  r.close
  if got.bytesize != accepted || writer.value != :closed
    ok_close_race = false
    break
  end
end
p [:concurrent_buffered_write_close, ok_close_race]

# 6. A large buffered write reaches the pipe in one piece beside the writes
#    of other threads. The reader is a child: a collection waits for a thread
#    that is in a blocking write.
r, w = IO.pipe
pid = fork do
  w.close
  runs = r.read.scan(/a+|b+|c+/)
  exit!(runs.sum(&:size) == 2_400_000 && runs.all? { |s| s.size % 20_000 == 0 } ? 0 : 1)
end
r.close
w.nonblock = false
io = IO.for_fd(w.fileno, "w", autoclose: false)
io.sync = false
%w[a b c].map { |c| Thread.new { 40.times { io.write(c * 20_000) } } }.each(&:join)
io.close
w.close
_, st = Process.waitpid2(pid)
p [:large_writes_whole, st.exitstatus]

# 7. A write that meets a reopen for reading raises or reaches the old pipe.
fifo = File.join(Dir.tmpdir, "sp_io_ro_fifo_#{Process.pid}_#{rand(1_000_000)}")
File.mkfifo(fifo)
begin
  keep = File.open(fifo, "r+")
  keep.sync = true
  keep.write("z")
  kept = 40.times.all? do
    r, w = IO.pipe
    w.nonblock = false
    io = IO.for_fd(w.fileno, "w", autoclose: false)
    io.sync = false
    accepted = 0
    writer = Thread.new do
      loop { accepted += io.write("a") }
    rescue IOError, Errno::EBADF
      :refused
    end
    reader = Thread.new { r.read }
    Thread.pass until accepted > 20
    io.reopen(fifo, "r")
    refused = writer.value == :refused
    io.close
    w.close
    got = reader.value.bytesize
    r.close
    refused && got == accepted
  end
  p [:write_beside_reopen_for_reading, kept]
  keep.close
ensure
  File.unlink(fifo) if File.exist?(fifo)
end
