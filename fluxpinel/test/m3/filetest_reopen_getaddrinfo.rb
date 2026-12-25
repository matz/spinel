# FileTest, IO#reopen of an object with to_io, and Socket.getaddrinfo with six
# arguments
require "socket"

p defined?(FileTest), FileTest.class
p FileTest.directory?("/"), FileTest.file?("/"), FileTest.exist?(__FILE__), FileTest.file?(__FILE__)
p FileTest.size(__FILE__) > 0, FileTest.zero?(__FILE__), FileTest.identical?(__FILE__, __FILE__)
p FileTest.respond_to?(:exist?), FileTest.respond_to?(:nope)

class Wrap
  def initialize(io) = @io = io
  def to_io = @io
end
f = File.open(File::NULL, "w")
g = f.dup
p g.reopen(Wrap.new(f)).class, g.path == f.path
class Odd
  def to_io = 1
end
begin
  f.dup.reopen(Odd.new)
rescue TypeError => e
  p e.class
end

p Socket.getaddrinfo("localhost", nil, Socket::AF_UNSPEC, Socket::SOCK_STREAM, 0, 1).size > 0
p Socket.getaddrinfo(nil, 80, :INET, :STREAM, 0, Socket::AI_PASSIVE).map { |r| r.values_at(0, 1, 3) }
p Socket.getaddrinfo(nil, 80, :INET, :STREAM, nil, nil).map { |r| r.values_at(0, 1, 3) }
p Socket.getaddrinfo(nil, 80, :INET, :STREAM, 0, 0, false).map { |r| r[3] }
p Socket.getaddrinfo(nil, 80, nil, :STREAM, 0, Socket::AI_PASSIVE).map { |r| r[3] }.sort
p Socket::AI_PASSIVE > 0, Socket::AI_NUMERICHOST > 0, Socket::AI_CANONNAME > 0

# the predicates of the mode and the owner, by FileTest and by File
%i[setuid? setgid? sticky? owned? grpowned? readable_real? writable_real? executable_real?
   world_readable? world_writable?].each do |n|
  p [n, FileTest.public_send(n, __FILE__), File.public_send(n, __FILE__), File.respond_to?(n)]
end

# a to_io that gives nil is read as a path
class Nil_io
  def to_io = nil
end
begin
  f.dup.reopen(Nil_io.new)
rescue TypeError => e
  p e.message
end

# a protocol is an Integer, and a canonical name needs a host where the platform says so
def refused
  yield
rescue TypeError => e
  p e.class, e.message
rescue SocketError => e
  p e.class, e.message
else
  p :value
end
refused { Socket.getaddrinfo(nil, 80, :INET, :STREAM, "x") }
refused { Socket.getaddrinfo(nil, 80, :INET, :STREAM, :tcp) }
refused { Socket.getaddrinfo(nil, 80, :INET, :STREAM, nil, Socket::AI_CANONNAME) }
