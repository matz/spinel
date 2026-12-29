# Preserving earlier buffered output when flushing before a nonblocking write
# or explicit flush times out with IO::TimeoutError, plus close on EPIPE,
# close_write flushing preserved output, and named FIFO draining under GC.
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
