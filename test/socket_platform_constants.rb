require "socket"

p Socket.const_defined?(:IFF_UP)
p defined?(Socket::IFF_LOOPBACK)
p Socket::Constants::IFF_BROADCAST == Socket::IFF_BROADCAST
p %i[IFF_DEBUG IFF_MULTICAST IFF_RUNNING].map { |name| Socket.const_defined?(name, false) }
p Socket::IPPORT_USERRESERVED == 5000
