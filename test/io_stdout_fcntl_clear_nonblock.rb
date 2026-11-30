# STDOUT reopened onto an IO.pipe write end, where STDOUT.write leaves the
# descriptor O_NONBLOCK: after STDOUT.fcntl clears the flag, a bare print
# and STDOUT.write leave the flag clear, and the reader gets each byte.
# The same after w.fcntl clears the flag on the file the two share.
F_GETFL = 3
F_SETFL = 4
O_NONBLOCK = RUBY_PLATFORM.include?("linux") ? 0x800 : 4
r, w = IO.pipe
save = STDOUT.dup
STDOUT.reopen(w)
STDOUT.write("x")
STDOUT.fcntl(F_SETFL, STDOUT.fcntl(F_GETFL) | O_NONBLOCK)
a = STDOUT.fcntl(F_GETFL) & O_NONBLOCK
STDOUT.fcntl(F_SETFL, STDOUT.fcntl(F_GETFL) & ~O_NONBLOCK)
b = STDOUT.fcntl(F_GETFL) & O_NONBLOCK
print "y"
STDOUT.write("z")
STDOUT.flush
c = STDOUT.fcntl(F_GETFL) & O_NONBLOCK
STDOUT.fcntl(F_SETFL, STDOUT.fcntl(F_GETFL) | O_NONBLOCK)
w.fcntl(F_SETFL, w.fcntl(F_GETFL) & ~O_NONBLOCK)
print "u"
STDOUT.write("v")
STDOUT.flush
d = STDOUT.fcntl(F_GETFL) & O_NONBLOCK
STDOUT.reopen(save)
w.close
p [a != 0, b, c, d, r.read]
