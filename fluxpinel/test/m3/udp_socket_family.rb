# UDPSocket.new with no family is an IPv4 socket; an address family that is
# no family is the system's error.

require "socket"

u = UDPSocket.new
u.bind("127.0.0.1", 0)
p u.class, u.addr[0], u.addr[3]
u.close
v = UDPSocket.open
p v.class
v.close
begin
  UDPSocket.new(999)
rescue SystemCallError => e
  p e.class
end
