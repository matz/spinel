# sync is about writes: a read of a sync terminal takes all that has arrived
require "io/console"
require "pty"
m, s = PTY.open
p m.sync, s.sync
s.raw!
m.write("abcdef")
p IO.select([s], nil, nil, 5) != nil
p s.getc
p IO.select([s], nil, nil, 0) != nil, s.read(2), s.getbyte
s.ungetc("z")
p s.readpartial(10), (s.read_nonblock(5) rescue $!.class)
m.write("line one\nline two\nrest")
p s.gets, s.gets, s.read(4)
s.write("out")
p m.readpartial(10)
t = Thread.new { s.getc }
Thread.pass
m.write("q")
p t.value
d = s.dup
m.write("dup")
p d.read(3)
m.close
p((s.getc rescue $!.class))
