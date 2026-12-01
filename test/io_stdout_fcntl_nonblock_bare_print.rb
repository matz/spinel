# STDOUT reopened onto a blocking pipe end that is not the program's own
# IO.pipe end (an IO.for_fd handle), with sync false, and made O_NONBLOCK
# afterwards by STDOUT.fcntl: a bare print ahead of a print longer than the
# room left in the full pipe reaches the reader first, and the reader gets
# each byte.
F_GETFL = 3
F_SETFL = 4
O_NONBLOCK = RUBY_PLATFORM.include?("linux") ? 0x800 : 4
save = STDOUT.dup
r, w = IO.pipe
STDOUT.reopen(IO.for_fd(w.fileno, autoclose: false))
STDOUT.sync = false
print "a"
STDOUT.fcntl(F_SETFL, STDOUT.fcntl(F_GETFL) | O_NONBLOCK)
filled = 0
begin
  loop { filled += w.write_nonblock("x" * 4096) }
rescue IO::WaitWritable
end
big = "z" * 200_000
n = filled + 2 + big.size + 1
reader = Thread.new do
  s = +""
  s << r.readpartial(65536) while s.size < n
  s
end
print "b"
print big
puts
$stdout.flush
t = reader.join(10)
STDOUT.reopen(save)
data = t ? t.value : ""
p [data.size == n, data.count("a"), data.count("b"), data.count("z"), data.index("a").to_i < data.index("b").to_i, data.end_with?("z\n")]
