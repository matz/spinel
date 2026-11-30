# O_NONBLOCK set and cleared on an IO.pipe write end before its first write
# stays clear after the write, and a large write then completes
F_GETFL = 3
F_SETFL = 4
O_NONBLOCK = RUBY_PLATFORM.include?("linux") ? 0x800 : 4
r, w = IO.pipe
w.fcntl(F_SETFL, w.fcntl(F_GETFL) | O_NONBLOCK)
w.fcntl(F_SETFL, w.fcntl(F_GETFL) & ~O_NONBLOCK)
w.write("a")
p w.fcntl(F_GETFL) & O_NONBLOCK
reader = Thread.new { r.read(200_001).bytesize }
w.write("b" * 200_000)
w.close
p reader.join(5)&.value
# O_NONBLOCK cleared and set again before the first write stays set, and a
# large write waits for room
r2, w2 = IO.pipe
w2.fcntl(F_SETFL, w2.fcntl(F_GETFL) & ~O_NONBLOCK)
w2.fcntl(F_SETFL, w2.fcntl(F_GETFL) | O_NONBLOCK)
reader2 = Thread.new { r2.read(200_000).bytesize }
w2.write("c" * 200_000)
p w2.fcntl(F_GETFL) & O_NONBLOCK != 0
w2.close
p reader2.join(5)&.value
# a buffered handle that is made non-blocking writes its buffered bytes first
r3, w3 = IO.pipe
io3 = IO.for_fd(w3.fileno, autoclose: false)
io3.sync = false
io3.write("a")
io3.fcntl(F_SETFL, io3.fcntl(F_GETFL) | O_NONBLOCK)
io3.write("b")
io3.close
w3.close
p r3.read
# a dup of a handle on a non-blocking pipe, made non-blocking again, waits
# for room in a large write
r4, w4 = IO.pipe
w4.fcntl(F_SETFL, w4.fcntl(F_GETFL) | O_NONBLOCK)
io4 = IO.for_fd(w4.fileno, autoclose: false)
d4 = io4.dup
d4.sync = false
d4.fcntl(F_SETFL, d4.fcntl(F_GETFL) | O_NONBLOCK)
reader4 = Thread.new { sleep 0.2; r4.read.bytesize }
n4 = d4.write("d" * 200_000)
d4.close
io4.close
w4.close
p [n4, reader4.join(5)&.value]
# O_NONBLOCK cleared and set on an IO.pipe write end after its first write,
# then cleared through a dup, stays clear after the next write
r5, w5 = IO.pipe
w5.write("a")
w5.fcntl(F_SETFL, w5.fcntl(F_GETFL) & ~O_NONBLOCK)
w5.fcntl(F_SETFL, w5.fcntl(F_GETFL) | O_NONBLOCK)
d5 = w5.dup
d5.fcntl(F_SETFL, d5.fcntl(F_GETFL) & ~O_NONBLOCK)
w5.write("b")
p w5.fcntl(F_GETFL) & O_NONBLOCK
d5.close
w5.close
p r5.read
