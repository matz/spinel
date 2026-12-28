# IO#ioctl with a splat, where the program defines no ioctl of its own
FIONREAD = RUBY_PLATFORM.include?("linux") ? 0x541B : 0x4004667f

r, w = IO.pipe
w.write "abc"
x = [r, 1][0]
s = [0].pack("i")
args = [FIONREAD, s]
p r.ioctl(*args), s.unpack1("i")
r.read(1)
p x.ioctl(*args), s.unpack1("i")
p x.ioctl(FIONREAD, *[], s), r.ioctl(FIONREAD, *[], s)
args << 1
[r, x].each do |io|
  io.ioctl(*args)
rescue ArgumentError => e
  puts e.message
end
