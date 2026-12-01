# STDOUT reopened onto a blocking pipe end (an IO.for_fd handle) with sync
# false, the pipe full and a bare print in the stream's buffer: STDOUT.fcntl
# sets O_NONBLOCK while a reader thread waits to drain the pipe, and the
# reader gets each byte in order.
F_GETFL = 3
F_SETFL = 4
O_NONBLOCK = RUBY_PLATFORM.include?("linux") ? 0x800 : 4
save = STDOUT.dup
r, w = IO.pipe
STDOUT.reopen(IO.for_fd(w.fileno, autoclose: false))
STDOUT.sync = false
filled = 0
begin
  loop { filled += w.write_nonblock("x" * 4096) }
rescue IO::WaitWritable
end
w.fcntl(F_SETFL, w.fcntl(F_GETFL) & ~O_NONBLOCK)
print "a"
n = filled + 3
reader = Thread.new do
  s = +""
  s << r.readpartial(65536) while s.size < n
  s
end
STDOUT.fcntl(F_SETFL, STDOUT.fcntl(F_GETFL) | O_NONBLOCK)
print "b"
puts
$stdout.flush
t = reader.join(10)
STDOUT.reopen(save)
data = t ? t.value : ""
p [data.size == n, data.count("a"), data.count("b"), data.index("a").to_i < data.index("b").to_i, data.end_with?("b\n")]
