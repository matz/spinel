# Socket.getaddrinfo's protocol and flags: a protocol picks the matching
# socket types, AI_PASSIVE the wildcard address for no host, AI_NUMERICHOST
# refuses a name, and a socket type the protocol has not is an error.
require "socket"

def try(label)
  puts "#{label}: #{yield.inspect}"
rescue Socket::ResolutionError
  puts "#{label}: Socket::ResolutionError"
end

passive = Socket::AI_PASSIVE
rows = ->(list) { list.map { |row| row[0, 4] } }
try("passive") { rows.(Socket.getaddrinfo(nil, 9, :INET, :STREAM, nil, passive)) }
try("passive, IPv6") { rows.(Socket.getaddrinfo(nil, 9, :INET6, :STREAM, nil, passive)) }
try("not passive") { rows.(Socket.getaddrinfo(nil, 9, :INET, :STREAM, nil, 0)) }
try("nil flags") { rows.(Socket.getaddrinfo(nil, 9, :INET, :STREAM, nil, nil)) }
try("a host") { rows.(Socket.getaddrinfo("127.0.0.1", 9, nil, :STREAM, nil, passive)) }
try("no host text") { rows.(Socket.getaddrinfo("", 9, nil, :STREAM)) }

tcp, udp = Socket::IPPROTO_TCP, Socket::IPPROTO_UDP
try("TCP") { Socket.getaddrinfo("127.0.0.1", 9, nil, nil, tcp).map { |row| row[5, 2] }.first == [Socket::SOCK_STREAM, tcp] }
try("UDP") { Socket.getaddrinfo("127.0.0.1", 9, nil, nil, udp).map { |row| row[5, 2] }.first == [Socket::SOCK_DGRAM, udp] }
try("STREAM over UDP") { Socket.getaddrinfo("127.0.0.1", 9, nil, :STREAM, udp) }

icmp = Socket::IPPROTO_ICMP
try("a protocol without ports") { Socket.getaddrinfo("127.0.0.1", 9, nil, nil, icmp).map { |row| row[1] } }
try("no such port") { Socket.getaddrinfo("127.0.0.1", -1) }
try("no such port of it") { Socket.getaddrinfo("127.0.0.1", -1, nil, nil, icmp) }
try("no such port, an Addrinfo") { Addrinfo.getaddrinfo("127.0.0.1", -1, nil, :STREAM) }

numeric = Socket::AI_NUMERICHOST
try("numeric host") { rows.(Socket.getaddrinfo("127.0.0.1", 9, nil, :STREAM, nil, numeric)) }
try("a name") { Socket.getaddrinfo("localhost", 9, nil, :STREAM, nil, numeric) }

# with the reverse_lookup argument after them, and values known at run time
[[tcp, passive | numeric, false], [nil, passive, nil]].each do |protocol, flags, reverse|
  try("run-time values") { rows.(Socket.getaddrinfo("127.0.0.1", 9, :INET, :STREAM, protocol, flags, reverse)) }
end
