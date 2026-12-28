# the NameError of a constant Socket has not got names Socket as its receiver
require "socket"
begin
  Socket.const_get(:NO_SUCH_SOCKET_CONST)
rescue NameError => e
  p e.message, e.name, e.receiver
end
begin
  Socket::NO_SUCH_CONST
rescue NameError => e
  p e.message, e.name, e.receiver
end
p Socket.const_get(:AF_INET) == Socket::AF_INET
