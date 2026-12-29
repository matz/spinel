# A child process (via spawn, fork, or SCM_RIGHTS) may clear O_NONBLOCK on a
# shared open file description without notifying the parent. Connected stream
# sockets must not trust a cached O_NONBLOCK state after an external handoff,
# so write_nonblock and blocking write never hang in write(2) / send(2).
require "socket"
require "io/nonblock"

if ENV["SPINEL_NB_CLEAR_FD"]
  ready_fd = ENV["SPINEL_NB_READY_FD"]
  if ready_fd
    r = IO.for_fd(ready_fd.to_i, autoclose: false)
    r.read(1)
  end
  s = IO.for_fd(ENV["SPINEL_NB_CLEAR_FD"].to_i, autoclose: false)
  s.nonblock = false
  done_fd = ENV["SPINEL_NB_DONE_FD"]
  if done_fd
    w = IO.for_fd(done_fd.to_i, autoclose: false)
    w.write("d")
  end
  exit 0
end

def fill_socket(w)
  chunk = "x" * 4096
  total = 0
  loop do
    n = w.write_nonblock(chunk, exception: false)
    break if n == :wait_writable
    total += n
  end
  total
end

def child_cmd
  $0.end_with?(".rb") ? ["ruby", $0] : [$0]
end

# 1. Process.spawn with in/out/err all :close and extra fd 3 => b.
a, b = UNIXSocket.pair
fill_socket(b)
pid = Process.spawn({ "SPINEL_NB_CLEAR_FD" => "3" }, *child_cmd,
                    in: :close, out: :close, err: :close, 3 => b)
Process.wait(pid)
raise "child failed: #{$?.inspect}" unless $?.success?
p b.write_nonblock("x", exception: false)
raised = begin
  b.write_nonblock("x")
  nil
rescue IO::WaitWritable
  :wait_writable_exc
end
p raised
a.close
b.close

# 2. Live child clears O_NONBLOCK AFTER parent already called write_nonblock
# post-spawn (verifies parent does not re-cache O_NONBLOCK for a shared fd).
a, b = UNIXSocket.pair
fill_socket(b)
go_r, go_w = IO.pipe
done_r, done_w = IO.pipe
pid = Process.spawn(
  { "SPINEL_NB_CLEAR_FD" => "3", "SPINEL_NB_READY_FD" => "4", "SPINEL_NB_DONE_FD" => "5" },
  *child_cmd,
  in: :close, out: :close, err: :close,
  3 => b, 4 => go_r, 5 => done_w
)
go_r.close
done_w.close
pre = b.write_nonblock("x", exception: false)
go_w.write("g")
go_w.close
done = done_r.read(1)
done_r.close
Process.wait(pid)
raise "child failed: #{$?.inspect}" unless $?.success?
post = b.write_nonblock("x", exception: false)
p [pre, done, post]
a.close
b.close

# 3. Process.fork child clears O_NONBLOCK on shared socket; parent checks
# write_nonblock and a blocking write drained by a thread (safe on 1 worker).
a, b = UNIXSocket.pair
filled = fill_socket(b)
pid = Process.fork do
  b.nonblock = false
  exit!(0)
end
Process.wait(pid)
raise "child failed: #{$?.inspect}" unless $?.success?
p b.write_nonblock("x", exception: false)
extra = "y" * 8192
drainer = Thread.new do
  got = 0
  want = filled + extra.bytesize
  while got < want
    s = a.read(want - got)
    break unless s
    got += s.bytesize
  end
  got
end
written = b.write(extra)
b.close
got = drainer.value
a.close
p [written == extra.bytesize, got == filled + extra.bytesize]

# 4. SCM_RIGHTS sends a socket created AFTER fork to a child that clears O_NONBLOCK.
ctrl_p, ctrl_c = UNIXSocket.pair
pid = Process.fork do
  ctrl_p.close
  msg = ctrl_c.recvmsg(16, 0, nil, scm_rights: true)
  shared = msg[3].unix_rights[0]
  shared.nonblock = false
  shared.close
  ctrl_c.write("k")
  ctrl_c.close
  exit!(0)
end
ctrl_c.close
a, b = UNIXSocket.pair
fill_socket(b)
ctrl_p.sendmsg("x", 0, nil, Socket::AncillaryData.unix_rights(b))
ack = ctrl_p.read(1)
ctrl_p.close
Process.wait(pid)
raise "child failed: #{$?.inspect}" unless $?.success?
p [ack, b.write_nonblock("x", exception: false)]
a.close
b.close

# 5. Shared nonblocking pipe writer via IO.for_fd with sync = false still parks
# and writes the full payload instead of buffering or returning a short count.
pr, pw = IO.pipe
pw.nonblock = true
shared_w = IO.for_fd(pw.fileno, "w", autoclose: false)
shared_w.sync = false
payload = "p" * 200_000
reader = Thread.new do
  got = 0
  while got < payload.bytesize
    s = pr.read(payload.bytesize - got)
    break unless s
    got += s.bytesize
  end
  got
end
n_written = shared_w.write(payload)
shared_w.flush
pw.close
got_pipe = reader.value
pr.close
p [n_written == payload.bytesize, got_pipe == payload.bytesize]
