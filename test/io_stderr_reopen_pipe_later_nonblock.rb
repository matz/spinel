# STDERR.reopen(w) while w is buffered and blocking, then a write through w
# sets the shared pipe non-blocking: a write to STDERR past the pipe's room
# waits for the reader, and the reader gets each byte.
r, w = IO.pipe
w.sync = false
STDERR.reopen(w)
w.sync = true
w.write("x")
n = 300_000
reader = Thread.new { r.read(n + 1).bytesize }
STDERR.write("y" * n)
STDERR.flush
p reader.join(10) ? reader.value : :hung
$stdout.flush
exit!(0)
