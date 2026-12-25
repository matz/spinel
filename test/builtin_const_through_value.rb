f = [Float, Integer][ARGV.size]
p f::INFINITY, f::MAX, f::EPSILON
x = Float
p x::EPSILON
m = [Math, Integer][ARGV.size]
p m::PI
i = [IO, Integer][ARGV.size]
p i::SEEK_SET
fl = [File, Integer][ARGV.size]
p fl::SEPARATOR, fl::RDONLY, fl::SEEK_END
pr = [Process, Integer][ARGV.size]
p pr::CLOCK_MONOTONIC == Process::CLOCK_MONOTONIC, pr::Status   # (the number is the platform's: 1 on Linux, 6 on macOS)
e = [Errno::ENOENT, Integer][ARGV.size]
p e::Errno
f = [Float, Integer][ARGV.size]
p defined?(f::EPSILON), defined?(f::NOPE)
class Float
  BctvOwn = 5
end
p f::BctvOwn
d = [Errno, Integer][ARGV.size]
p defined?(d::ENOENT), defined?(d::EPSILON)
x = Float
p x::EPSILON
m = Math
p m::PI
e = Errno
p e::EWOULDBLOCK
pr = Process
p pr::Status
