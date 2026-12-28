# a constant the program writes on Socket hides the system's only once the write has run
require "socket"
class Socket
  AF_INET = 77 if ARGV.size > 5
  SOCK_STREAM = 78 if ARGV.size < 5
end
system_inet = Addrinfo.tcp("127.0.0.1", 80).afamily
["AF_INET"].each { |n| p Socket.const_get(n) == system_inet, Socket.const_defined?(n) }
["SOCK_STREAM"].each { |n| p Socket.const_get(n), Socket.const_defined?(n) }
k = [Socket, String][ARGV.size]
["AF_INET"].each { |n| p k.const_get(n) == system_inet, k.const_defined?(n) }
["SOCK_STREAM"].each { |n| p k.const_get(n) }
