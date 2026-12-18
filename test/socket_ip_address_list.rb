# Socket.ip_address_list: an Addrinfo of no socket type for each address of
# the host's interfaces (the addresses themselves differ by host)
require 'socket'
l = Socket.ip_address_list
p l.class, l.empty?
p l.all? { |a| a.instance_of?(Addrinfo) }
p l.all? { |a| [Socket::AF_INET, Socket::AF_INET6].include?(a.afamily) }
p l.all? { |a| a.ip_port == 0 && !a.ip_address.empty? && a.socktype == 0 }
p l.any? { |a| a.ipv4_loopback? || a.ipv6_loopback? }
