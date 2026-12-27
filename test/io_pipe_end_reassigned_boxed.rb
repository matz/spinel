# an end of IO.pipe whose local another write gives a boxed value is held boxed
r, w = IO.pipe
w = [1, w][ARGV.size + 1]
w.write("a")
p r.read(1)
r2, w2 = IO.pipe
pr = proc { w2 = { k: w2 }[:k]; r2.read(1) }
w2.write("b")
p pr.call
w2.write("c")
p pr.()
r3, w3 = IO.pipe
r3 = { k: r3 }[:k]
w3 << "xy"
w3.close
p r3.read
def m
  a, b = IO.pipe
  b.puts "hi"
  b.close
  a = nil if ARGV.size > 9
  l = -> { a = { a => 1 }.keys[0]; a.gets }
  l.call
end
p m
r4 = 5
r4, w4 = IO.pipe
w4.print "q"
w4.close
p r4.read
require "socket"
s1, s2 = UNIXSocket.pair
s2 = [1, s2][ARGV.size + 1]
s2.write("zz")
s2.close
p s1.read
