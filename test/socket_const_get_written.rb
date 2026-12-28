# Socket.const_get finds Socket's constants first, then those the program gives Object, however it writes them
require "socket"
Object::APP_PORT = 123
APP_A, Object::APP_B = 1, 2
APP_C ||= 3
APP_NAME = "app"
AF_INET = 77
class Options
  AF_UNIX = "an option"
  SOCK_STREAM ||= :option
end
p Socket.const_get(:APP_PORT), Socket.const_get(:APP_A), Socket.const_get("APP_B"), Socket.const_get(:APP_C)
p Socket.const_get(:APP_NAME)
p Socket.const_get(:AF_INET) == Socket::AF_INET, AF_INET
p Socket.const_get(:AF_UNIX) == Socket::AF_UNIX, Socket.const_get(:SOCK_STREAM) == Socket::SOCK_STREAM, Options::AF_UNIX
module Net
  AF_INET6 = "a module's"
end
p Socket.const_get(:AF_INET6) == Socket::AF_INET6, Net::AF_INET6
p defined?(Socket.const_get(:APP_NAME)), defined?((Socket.const_get(:APP_NAME))), defined?(Socket.const_get(:AF_INET))
