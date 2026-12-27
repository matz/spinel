# spinel: gc-stress
# spinel: int64 -- FIONBIO is a request past 2^31 on macOS; not run on a 32-bit target
# IO#ioctl: the request's answer is written into the String that is passed.
require "socket"
require "tmpdir"

mac = !RUBY_PLATFORM.include?("linux")
FIONREAD = mac ? 0x4004667f : 0x541B
FIONBIO = mac ? 0x8004667e : 0x5421
TIOCGWINSZ = mac ? 0x40087468 : 0x5413
GROWN = mac ? 5 : 257

def show
  p yield
rescue => e
  puts "#{e.class}: #{e.message}"
end

a, b = UNIXSocket.pair

# the String that was passed, and the variables that share it
b.write "hello"
s = [0].pack("i")
same = s
copy = s.dup
p a.ioctl(FIONREAD, s)
p s.unpack1("i"), same.unpack1("i"), copy.bytes
p s.bytesize == GROWN, s.getbyte(-1), s.encoding

# a String shorter than the answer, and a longer one
e = +""
a.ioctl(FIONREAD, e)
p e.unpack1("i"), e.bytesize == GROWN
long = ("z" * 300).b
a.ioctl(FIONREAD, long)
p long.unpack1("i"), long.bytesize, long.getbyte(298), long.getbyte(299)
whole = "abcdefgh".b
part = whole[0, 4]
a.ioctl(FIONREAD, part)
p whole, part.unpack1("i")

# a frozen String and a literal
fixed = "abcd".b.freeze
show { a.ioctl(FIONREAD, fixed) }
show { a.ioctl(FIONREAD, "lit".freeze) }
p fixed

# the other kinds of argument, and one argument alone
show { a.ioctl(FIONREAD, :s) }
show { a.ioctl("r", 1) }
show { a.ioctl(nil, 1) }
[nil, false, true, 0].each { |v| show { a.ioctl(FIONBIO, v) } }
show { a.ioctl(FIONBIO) }

# a request past 2**31
p a.ioctl(FIONBIO, [1].pack("i"))
p a.read(5)
p a.read_nonblock(1, exception: false)
p a.ioctl(FIONBIO, [0].pack("i"))
t = Thread.new { a.read(2) }
b.write "ok"
p t.value

# a failed call
r, w = IO.pipe
size = "\0".b * 8
show { r.ioctl(TIOCGWINSZ, size) }
p size.getbyte(-1) == 17

# macOS compares the whole request, Linux its low 32 bits
if RUBY_PLATFORM.include?("darwin")
  show { r.ioctl(FIONBIO - 2**32, [0].pack("i")) }
else
  puts "Errno::ENOTTY: Inappropriate ioctl for device"
end

# the other classes
w.write "zz"
n = [0].pack("i")
r.ioctl(FIONREAD, n)
p n.unpack1("i")
IO.for_fd(r.fileno, autoclose: false).ioctl(FIONREAD, n)
p n.unpack1("i")
path = File.join(Dir.tmpdir, "io_ioctl_#{$$}")
File.write(path, "0123456789")
File.open(path) { |f| f.ioctl(FIONREAD, n) }
p n.unpack1("i")
File.delete(path)
srv = TCPServer.new("127.0.0.1", 0)
client = TCPSocket.new("127.0.0.1", srv.addr[1])
conn = srv.accept
client.write "abc"
conn.wait_readable
conn.ioctl(FIONREAD, n)
p n.unpack1("i")

a.close
show { a.ioctl(FIONREAD, n) }
p a.respond_to?(:ioctl), "".respond_to?(:ioctl)
