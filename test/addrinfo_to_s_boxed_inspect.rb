require "socket"

# Addrinfo#to_s is the packed sockaddr, typed or boxed (its first two bytes
# are the family, which BSD lays out with a length byte, so only the port and
# the address are printed)
a = Addrinfo.udp("127.0.0.1", 53)
p a.to_s.byteslice(2, 6)
p a.to_s == a.to_sockaddr
p "#{a}".bytesize
p "#{a}".encoding
p a.to_sockaddr.encoding
p Socket.sockaddr_in(53, "127.0.0.1") == a.to_s
p Socket.sockaddr_in(53, "127.0.0.1").encoding

# a boxed one inspects as the typed one does
p [a]
p [a].to_s == "[#{a.inspect}]"
puts [a].join.bytesize
b = ["x", a]
p b
p b[1]
p b[1].to_s.bytesize
p "#{b[1]}".bytesize
