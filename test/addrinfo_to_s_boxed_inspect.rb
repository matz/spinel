require "socket"

# Addrinfo#to_s is the packed sockaddr, typed or boxed
a = Addrinfo.udp("127.0.0.1", 53)
p a.to_s
p a.to_s == a.to_sockaddr
p "#{a}".bytesize
p "#{a}".encoding
p a.to_sockaddr.encoding
p Socket.sockaddr_in(53, "127.0.0.1")
p Socket.sockaddr_in(53, "127.0.0.1").encoding

# a boxed one inspects as the typed one does
p [a]
p [a].to_s
puts [a].join.bytesize
b = ["x", a]
p b
p b[1]
p b[1].to_s.bytesize
p "#{b[1]}".bytesize
