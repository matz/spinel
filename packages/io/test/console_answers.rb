# io/console as CRuby answers: echo= is the IO, a cursor= of no Array is a
# TypeError, a cursor reply of another shape is nil, getpass prompts on
# $stderr for the IO $stdin holds, and reads to "\n" whatever $/ is.
require "io/console"
require "pty"
m, s = PTY.open
p s.public_send(:echo=, true).equal?(s)
r, w = IO.pipe
w.sync = false
w.beep
p((r.read_nonblock(10) rescue :nothing))
begin; w.cursor = 5; rescue => e; p e.class; end
m.write("junk\e[xR"); sleep 0.1
p((s.cursor rescue $!.class))
saved = $stdin
$stdin = s
m.write("pw\n"); sleep 0.1
$stdin.getpass("P> ")
sleep 0.1
p((m.read_nonblock(100) rescue :none))
$stdin = saved
$/ = "w"
m.write("awb\n"); sleep 0.1
p s.getpass
m.write("typed\e[3;4R"); sleep 0.1
p s.cursor, s.getc
