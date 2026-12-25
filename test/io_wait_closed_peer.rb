# IO#wait on a pipe or a socket whose other end is closed. The bits are the
# system's (CRuby waits with poll(2) on Linux and with select(2) elsewhere), so
# only the ones asked for are printed.
require "io/wait"
require "socket"
def cls(x) = x.is_a?(IO) ? :io : x
def tell(name, io, dirs)
  bits = [IO::READABLE, IO::WRITABLE, IO::READABLE | IO::WRITABLE].map { |e| (io.wait(e, 0) || 0) & e }
  puts "#{name}: #{bits.inspect} #{dirs.map { |d| cls(io.wait(0, d)).inspect }.join(' ')}"
end
r, w = IO.pipe
r.close
p w.wait(IO::WRITABLE, 0).to_i & IO::WRITABLE, cls(w.wait(0, :w)), cls(w.wait_writable(0)), cls(w.wait(0.01, :w))
r, w = IO.pipe
w.close
p r.wait(IO::READABLE, 0), cls(r.wait(0, :r)), cls(r.wait_readable(0))
a, b = UNIXSocket.pair
b.close
tell("socket", a, [:r, :w, :rw])
r, w = IO.pipe
p cls(w.wait(0, :w)), cls(r.wait(0, :r)), r.wait(IO::READABLE, 0)
w << "x"
p r.wait(IO::READABLE, 0), cls(r.wait(0, :r))
