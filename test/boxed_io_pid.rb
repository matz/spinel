# IO#pid on a receiver held with other types: nil for a file, the child's
# pid for a pipe from IO.popen; a Process::Status answers its own pid.
f = File.open(__FILE__)
p f.pid
f = Comparable if ARGV.size > 99
g = [File.open(__FILE__), 1].first
x = g.pid
p x, x.nil?
io = IO.popen(["true"])
v = [io, 1].first
p v.pid.is_a?(Integer), v.pid == io.pid
pid = io.pid
io.close
s = [$?, 1].first
p s.pid == pid
