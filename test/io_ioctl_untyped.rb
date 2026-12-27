# IO#ioctl on a receiver whose class is found when the call runs, with a
# splat, and beside a class that defines its own ioctl.
require "socket"

FIONREAD = RUBY_PLATFORM.include?("linux") ? 0x541B : 0x4004667f

class Wrap
  attr_reader :buf
  def initialize(io) = (@io = io; @buf = [0].pack("i"))
  def to_io = @io
  def fill(io) = io.ioctl(FIONREAD, @buf)
end

class Mine
  def ioctl(request, arg = nil) = "mine #{request} #{arg.inspect}"
end

def pending(io)
  b = [0].pack("i")
  io.ioctl(FIONREAD, b)
  b.unpack1("i")
end

def call(io, request, arg) = io.ioctl(request, arg)

def show
  p yield
rescue => e
  puts "#{e.class}: #{e.message}"
end

a, b = UNIXSocket.pair
b.write "hello"
w = Wrap.new(a)
p pending(w.to_io), pending([a, 1][0])
p w.fill(a), w.buf.unpack1("i")
p call(a, FIONREAD, +"abcd"), call(Mine.new, 1, "s"), Mine.new.ioctl(2)

x = [a, 1][0]
s = [0].pack("i")
list = [s, 2]
p x.ioctl(FIONREAD, s) + 1, s.unpack1("i"), list[0].unpack1("i")
p x&.ioctl(FIONREAD, s), a&.ioctl(FIONREAD, s)

args = [FIONREAD, s]
p a.ioctl(*args), x.ioctl(*args), x.ioctl(FIONREAD, *[s])
p x.ioctl(FIONREAD, *[], s), x.ioctl(*[], FIONREAD, *[s]), Mine.new.ioctl(1, *[], 2)
show { x.ioctl }
show { x.ioctl(FIONREAD, s, 3) }
args << 3
show { a.ioctl(*args) }
show { x.ioctl(*args) }

p a.__send__(:ioctl, FIONREAD, s), x.public_send(:ioctl, FIONREAD, s), x.method(:ioctl).call(FIONREAD, s)

show { x.ioctl(FIONREAD, "lit".freeze) }
show { x.ioctl(FIONREAD, :s) }
show { [5, "s"][0].ioctl(FIONREAD, s) }
show { [nil, "s"][0].ioctl(FIONREAD, s) }
show { [File.stat("/"), 0][0].ioctl(FIONREAD, s) }
a.close
show { x.ioctl(FIONREAD, s) }
