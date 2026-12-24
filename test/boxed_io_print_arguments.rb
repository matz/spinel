def pr(io, *parts) = io.print(*parts) unless ARGV.any?
r, w = IO.pipe
pr(w, "p", 1, nil)
w.close
p r.read
def y(v) = yield(v)
y("emi") { |v| v } if ARGV.size > 99
$_ = "ok\n"
y($stdout) { |v| v }.print
y($stdout) { |v| v }.print(*[])
y($stdout) { |v| v }.print("a", *[1, 2], "b\n")
y($stdout) { |v| v }.puts(*[])
puts "done"
