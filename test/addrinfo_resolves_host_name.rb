# Addrinfo.tcp / .udp / .ip resolve a host name to its address, and #inspect
# shows the name it came from; a numeric address is taken as it is, and a
# port of 0 is not shown.
require "socket"

a = Addrinfo.tcp("localhost", 80)
p a.ip_port, a.ipv4? || a.ipv6?
p a.ip_address == "127.0.0.1" || a.ip_address == "::1"
p a.inspect.end_with?(":80 TCP (localhost)>")
u = Addrinfo.udp("localhost", 53)
p u.inspect.end_with?(":53 UDP (localhost)>")
i = Addrinfo.ip("localhost")
p i.ip_address == "127.0.0.1" || i.ip_address == "::1"
p i.inspect.end_with?(" (localhost)>")
p Addrinfo.tcp("127.0.0.1", 80)
p Addrinfo.tcp("::1", 80)
p Addrinfo.tcp("127.0.0.1", 0)
p Addrinfo.udp("127.0.0.1", 0)
p Addrinfo.ip("127.0.0.1")
p Addrinfo.ip("::1")
