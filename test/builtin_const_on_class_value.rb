v = ARGV.size > 99 ? 17 : Errno
p v::EWOULDBLOCK
w = ARGV.size > 99 ? Comparable : Errno
p w::ENOENT
x = ARGV.size > 99 ? Errno : Comparable
begin
  p x::EAGAIN
rescue NameError => e
  p e.message
end
def pick(k) = k::EPIPE
p pick(Errno)
class BcvApp
  module Errno; end
end
v = ARGV.size > 99 ? Errno : BcvApp::Errno
begin
  p v::ENOENT
rescue NameError => e
  p e.message
end
f = ARGV.size > 99 ? Integer : Float
p f::INFINITY
s = ARGV.size > 99 ? Integer : Process
p s::Status
m = ARGV.size > 99 ? Integer : Math
p m::PI
def own(k, n) = k.const_get(n)
f = ARGV.size > 99 ? Integer : Float
p f::INFINITY, f::EPSILON, f::DIG
m = ARGV.size > 99 ? Integer : Math
p m::PI, m::E
s = ARGV.size > 99 ? Integer : Process
p s::Status
io = ARGV.size > 99 ? Integer : File
p io::SEPARATOR
r = ARGV.size > 99 ? Integer : Regexp
p r::IGNORECASE
x = ARGV.size > 99 ? Float : Math
p x::PI
