# spinel: gc-stress
require "socket"
require "io/nonblock"
# One thread fills and drains a socket pair with write_nonblock and
# read_nonblock while another toggles O_NONBLOCK on a dup of the written
# end: the flag is the open file's, and a toggle between the write's own
# set and its write(2) left the write blocked, its reader being the same
# thread.
e, f = UNIXSocket.pair
g = f.dup
stop = false
tog = Thread.new { i = 0; until stop; g.nonblock = (i += 1).odd?; Thread.pass; end }
ok = true
20.times do
  chunk = "t" * 30_000
  sent = 0
  loop do
    n = f.write_nonblock(chunk, exception: false)
    break if n == :wait_writable
    sent += n
  end
  got = 0
  while (s = e.read_nonblock(1 << 16, exception: false)).is_a?(String)
    got += s.bytesize
  end
  ok &&= got == sent
end
stop = true
tog.join
p ok
