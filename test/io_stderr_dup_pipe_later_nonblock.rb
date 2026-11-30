# STDERR.dup after STDERR.reopen(w) for a buffered pipe end, then a write
# through w sets the shared pipe non-blocking: a write to the dup past the
# pipe's room waits for the reader, and the reader gets each byte.
r, w = IO.pipe
w.sync = false
STDERR.reopen(w)
d = STDERR.dup
w.sync = true
w.write("x")
n = 300_000
reader = Thread.new { r.read(n + 2).bytesize }
d.puts("a" * n)
d.flush
p d.sync
p reader.join(10) ? reader.value : :hung
$stdout.flush
exit!(0)
