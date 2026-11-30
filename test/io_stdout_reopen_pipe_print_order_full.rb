# A bare print to STDOUT, reopened onto an IO.pipe write end whose sync
# is false, reaches the pipe ahead of a later STDOUT.write that waits for
# room after write_nonblock filled the pipe, and the bytes are not lost.
save = STDOUT.dup
r, w = IO.pipe
w.sync = false
STDOUT.reopen(w)
print "A"
n = 0
begin
  loop { n += w.write_nonblock("x" * 4096) }
rescue IO::WaitWritable
end
reader = Thread.new do
  s = +""
  s << r.readpartial(65536) while s.size < n + 2
  s
end
STDOUT.write "B"
STDOUT.flush
t = reader.join(5)
STDOUT.reopen(save)
data = t ? t.value : ""
p [data.count("A"), data.count("B"), data.index("A").to_i < data.index("B").to_i, data.size == n + 2]
