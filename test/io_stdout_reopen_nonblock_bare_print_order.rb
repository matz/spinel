# STDOUT reopened onto a non-blocking pipe end that is not the program's
# own IO.pipe end (an IO.for_fd handle, as an inherited descriptor), with
# sync false: a bare print ahead of a print longer than the room left in
# the full pipe reaches the reader first, an empty puts into the full pipe
# writes one newline, and the reader gets each byte.
F_GETFL = 3
F_SETFL = 4
O_NONBLOCK = RUBY_PLATFORM.include?("linux") ? 0x800 : 4
save = STDOUT.dup
r, w = IO.pipe
w.fcntl(F_SETFL, w.fcntl(F_GETFL) | O_NONBLOCK)
STDOUT.reopen(IO.for_fd(w.fileno, autoclose: false))
STDOUT.sync = false
print "a"
filled = 0
begin
  loop { filled += w.write_nonblock("x" * 4096) }
rescue IO::WaitWritable
end
big = "z" * 200_000
empty = ARGV.first.to_s
n = filled + 1 + 1 + big.size + 1
reader = Thread.new do
  s = +""
  s << r.readpartial(65536) while s.size < n
  s
end
puts empty
print big
puts
$stdout.flush
t = reader.join(10)
STDOUT.reopen(save)
data = t ? t.value : ""
p [data.size == n, data.count("a"), data.count("z"), data.index("a").to_i < data.index("z").to_i, data.end_with?("z\n"), data.count("\n")]
