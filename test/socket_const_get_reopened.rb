# a constant the program writes on Socket is the program's, for a name known only at run time too
require "socket"
class Socket
  AF_INET = 77
end
%w[AF_INET SOCK_STREAM].each { |n| p Socket.const_get(n) == Socket.const_get(n.to_sym) }
["AF_INET"].each { |n| p Socket.const_get(n) }
["SOCK_STREAM"].each { |n| p Socket.const_get(n) == Socket::SOCK_STREAM, Socket.const_get(n.to_sym) == Socket::SOCK_STREAM }
