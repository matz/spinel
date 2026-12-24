# spinel: int64
# IO#wait: (events, timeout) answers the mask of the ready events, and
# (timeout, mode...) in any order the handle; buffered input is ready at once.
def try
  r = yield
  puts(r.is_a?(IO) ? "io" : r.inspect)
rescue ArgumentError, TypeError, RangeError, IOError, NoMethodError => e
  puts "#{e.class}: #{e.message}"
end

R = IO::READABLE
W = IO::WRITABLE
r, w = IO.pipe

puts "-- events, timeout"
try { r.wait(R, 0) }
try { w.wait(W, 0) }
try { w.wait(R | W, 0) }
try { w.wait(R, 0) }
try { w.wait(W, nil) }
try { r.wait(R, 0.01) }
try { w.wait(4.7, 0) }
try { w.wait(0, 0) }
try { w.wait(-1, 0) }
try { w.wait(W, -1) }
try { w.wait(W, "x") }
try { w.wait("w", 0) }
try { w.wait(nil, 0) }
try { w.wait(2**40, 0) }
try { w.wait(W, 2**70) }

puts "-- timeout, mode"
%i[w write writable rw read_write readable_writable].each do |m|
  try { w.wait(0, m) }
  try { w.wait(m) }
end
%i[r read readable].each { |m| try { r.wait(0, m) } }
try { w.wait(:r, 0, :w) }
try { w.wait(0, :r, :w, :rw) }
try { w.wait(*[0, :w]) }
try { r.wait(0) }
try { w.wait(0, :wrong) }
try { w.wait(0, 10, :r) }
try { w.wait(W, 0, :r) }
try { w.wait(nil, :w) }
try { w.wait(-1, :w) }
try { w.wait(Float::NAN, :w) }
try { w.wait("x", :w) }

puts "-- unread, then buffered"
w.write "ab\ncd\n"
try { r.wait(R, 0) }
try { r.wait(0, :r) }
r.gets
try { r.wait }
try { r.wait(0) }
try { r.wait(R, 0) }
try { r.wait(R | W, 0) }
try { r.wait(R, "unread") }
try { r.wait(0, :r) }
try { r.wait(0, :rw) }
try { r.wait(0, :w) }
try { r.wait(W, 0) }

puts "-- in a container"
[r, w].each do |io|
  slot = [io, 1, "s"][0]
  try { slot.wait(W, 0) }
  try { slot.wait(0, :w) }
  try { slot.wait(0, :r, :w) }
  try { slot.wait(*[0, :rw]) }
  try { slot.wait(0) }
end
try { [r, 1].first.wait }
try { [1, r].first.wait(0, :r) }
try { [1, r].first.wait }

puts "-- other end closed"
r.gets
w.close
try { r.wait(R, 0) }
try { r.wait(0) }
# (a writer whose reader has gone is writable on Linux, not on macOS)

puts "-- closed"
r.close
try { r.wait(R, 0) }
try { r.wait(R, "x") }
try { r.wait(0, :r) }
try { r.wait }
try { r.wait(0, :wrong) }
try { r.wait(0, 0) }

puts "-- a file, and a timeout of the handle's own"
File.open(__FILE__) do |f|
  try { f.wait(R | W, 0) }
  try { f.wait(0, :w) }
end
r, w = IO.pipe
r.timeout = 0.01
try { r.wait }
try { r.wait(R, nil) }
try { r.wait(:r) }

puts "-- woken by another thread"
t = Thread.new { r.wait(R, 10) }
Thread.pass until t.stop?
w << "x"
p t.value
r.read(1)
t = Thread.new { r.wait(:r, 10) }
Thread.pass until t.stop?
p t.status
t.kill
p t.join.equal?(t)

puts "-- a ConditionVariable in a container"
m = Mutex.new
cv = ConditionVariable.new
box = [cv, 1]
m.synchronize { p box[0].wait(m, 0.01).equal?(cv) }
