# read_nonblock returns the bytes an ungetc pushed back, then the bytes the
# stream already holds, and does not wait for more.
r, w = IO.pipe
w.write("ABC")
p r.getc
r.ungetc("X")
p r.read_nonblock(10)
p r.read_nonblock(10, exception: false)
w.close
p r.read_nonblock(10, exception: false)
