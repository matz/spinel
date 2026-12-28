# Socket.const_defined? and const_get look past the system's constants: IO's
# and Object's are reached too, unless inherit is false.
require "socket"
require "json"

AA = 1
module Outer
  BAR = 2
end

p Socket.const_defined?(:AA), Socket.const_defined?("AA"), Socket.const_defined?(:String)
p Socket.const_defined?(:AA, false), Socket.const_defined?(:AA, true), Socket.const_defined?(:NOPE)
p Socket.const_defined?(:AF_INET), Socket.const_defined?(:AF_INET, false)
p Socket.const_defined?(:SEEK_SET), Socket.const_defined?(:SEEK_SET, false), Socket.const_defined?(:WaitReadable)
p Socket.const_defined?("Outer::BAR"), Socket.const_defined?("Outer::NOPE"), Socket.const_defined?("Constants::AF_INET")
p Socket::Constants.const_defined?(:AA), Socket::Constants.const_defined?(:AF_INET)
p Socket.const_defined?(:LATER)
LATER = 1
p Socket.const_defined?(:LATER)

def ask(name) = Socket.const_defined?(name)
def ask2(name, inherit) = Socket.const_defined?(name, inherit)
["AA", :AA, "String", "AF_INET", "NOPE", "Outer::BAR", "Constants::AF_INET", "::AA", "::NOPE"].each do |n|
  p [n, ask(n), ask2(n, true), ask2(n, false), ask2(n, nil)]
end
i = 0
p Socket.const_defined?((i += 1; "AA")), i
[Socket, TCPSocket, String].each { |k| p [k, k.const_defined?(:AA), k.const_defined?(["AA"].first), k.const_defined?(:NOPE)] }
begin
  ask("lower")
rescue NameError => e
  p e.message, e.name, e.receiver
end
begin
  ask(3)
rescue TypeError => e
  p e.message
end

def get(name) = Socket.const_get(name)
p get("AA"), get(:AA), get("AF_INET") == Socket::AF_INET, get(:SOCK_STREAM) == Socket::SOCK_STREAM
p Socket.const_get(:AF_INET) == Socket::AF_INET
[Socket, String].each do |k|
  p k.const_get(["AF_INET"].first) == Socket::AF_INET
rescue NameError => e
  p e.message
end

# the other builtins: a path from Object, and an exception class of their own
p TCPSocket.const_defined?("Outer::BAR"), String.const_defined?("Outer::BAR"), String.const_defined?("Outer::NOPE")
p JSON.const_defined?(:ParserError), JSON.const_defined?(:NOPE), Math.const_defined?(:DomainError)
