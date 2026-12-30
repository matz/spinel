# io/console on a terminal (a pty's slave): echo? and echo=, the flushes,
# and getpass with and without a prompt. Input written with echo off comes
# back with no echo; the master side sees what getpass writes.
require "io/console"
require "pty"
m, s = PTY.open
p s.echo?
s.echo = false
p s.echo?
m.write("quiet\n")
sleep 0.1
p s.gets
echoed = begin
  m.read_nonblock(100)
rescue IO::WaitReadable
  :none
end
p echoed
s.echo = true
p s.echo?
p s.iflush.equal?(s), s.oflush.equal?(s), s.ioflush.equal?(s)
m.write("secret\n")
sleep 0.1
p s.getpass("Password: ")
sleep 0.1
p m.read_nonblock(100)
p s.echo?
m.write("x\n")
p s.getpass
r, w = IO.pipe
[-> { r.echo? }, -> { w.echo = true }, -> { r.iflush }].each do |l|
  l.call
rescue SystemCallError => e
  p e.class
end
