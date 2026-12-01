# STDERR reopened onto a non-blocking pipe end that is not the program's
# own IO.pipe end (an IO.for_fd handle, as an inherited descriptor), then
# `sync = false` and dup: syswrite on the duplicate waits for room in the
# full pipe, and the reader gets each byte.
F_GETFL = 3
F_SETFL = 4
O_NONBLOCK = RUBY_PLATFORM.include?("linux") ? 0x800 : 4
r, w = IO.pipe
w.fcntl(F_SETFL, w.fcntl(F_GETFL) | O_NONBLOCK)
inherited = IO.for_fd(w.fileno, autoclose: false)
STDERR.reopen(inherited)
STDERR.sync = false
d = STDERR.dup
n = 300_000
s = "y" * n
reader = Thread.new { r.read(n).bytesize }
off = 0
begin
  off += d.syswrite(s.byteslice(off, n - off)) while off < n
  p off
rescue => e
  p e.class
end
p d.sync
p reader.join(10) ? reader.value : :hung
$stdout.flush
exit!(0)
