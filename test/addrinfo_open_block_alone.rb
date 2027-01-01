# Addrinfo#listen and #bind with a block, in a program where every such call
# is an Addrinfo's: the opener then knows the socket's class as it is
# compiled, and yields it all the same.
require "socket"
kept = nil
opened = Addrinfo.tcp("127.0.0.1", 0).listen { |s| kept = s; s.local_address.ip_address }
p opened, kept.closed?
p Addrinfo.udp("127.0.0.1", 0).bind { |s| s.class }
plain = Addrinfo.tcp("127.0.0.1", 0).listen
p plain.class, plain.closed?
plain.close
