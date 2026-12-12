# Clearing O_NONBLOCK via fcntl(F_SETFL) on an unrelated socket must not
# invalidate wown on newly created IO.pipe write ends (or their dup / reopen
# handles), so their first write still promotes them to O_NONBLOCK.
require "socket"

F_GETFL = 3
F_SETFL = 4
O_NONBLOCK = RUBY_PLATFORM.include?("linux") ? 0x800 : 4

r1, w1 = IO.pipe
r2, w2 = IO.pipe
d2 = w2.dup
r3, w3 = IO.pipe
r3_tmp, w3_tmp = IO.pipe
w3_tmp.reopen(w3)

s1, s2 = UNIXSocket.pair
s1.fcntl(F_SETFL, s1.fcntl(F_GETFL) & ~O_NONBLOCK)

w1.write("a")
d2.write("b")
w3_tmp.write("c")

p [(w1.fcntl(F_GETFL) & O_NONBLOCK) != 0,
   (d2.fcntl(F_GETFL) & O_NONBLOCK) != 0,
   (w3_tmp.fcntl(F_GETFL) & O_NONBLOCK) != 0]
p [r1.read(1), r2.read(1), r3.read(1)]

[s1, s2, r1, w1, r2, w2, d2, r3, w3, r3_tmp, w3_tmp].each(&:close)
