# STDERR.reopen(w) for a pipe end that a write set non-blocking and that
# `sync = false` made buffered: a write past the pipe's room waits for the
# reader, and the reader gets each byte.
r, w = IO.pipe
w.write("x")
w.sync = false
STDERR.reopen(w)
n = 300_000
reader = Thread.new { r.read(n + 1).bytesize }
STDERR.write("y" * n)
STDERR.flush
p STDERR.sync
p reader.join(10) ? reader.value : :hung
$stdout.flush
exit!(0)
