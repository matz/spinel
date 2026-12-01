# STDOUT reopened onto an IO.pipe write end whose sync is false, after
# STDOUT.write left the descriptor non-blocking: a bare print, puts and p
# of a String, and puts of an Array of Strings and of a value of more than
# one class, longer than the pipe's free space wait for the reader, and
# the reader gets each byte.
save = STDOUT.dup
r, w = IO.pipe
w.sync = false
STDOUT.reopen(w)
STDOUT.write("B")
big = "z" * 200_000
line = "q" * 100_000
mixed = [line, 1]
n = 1 + big.size + 5 * (line.size + 1) + line.inspect.size + 1
reader = Thread.new do
  s = +""
  s << r.readpartial(65536) while s.size < n
  s
end
print big
puts line
$stdout.puts line
p line
puts [line, line]
puts mixed.first
$stdout.flush
t = reader.join(10)
STDOUT.reopen(save)
data = t ? t.value : ""
p [data.size == n, data.count("z"), data.count("q"), data.count("\n")]
