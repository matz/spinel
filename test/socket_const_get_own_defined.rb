# Socket.const_get does not call the program's own Socket.const_defined?
require "socket"
APP_NAME = "app"
def Socket.const_defined?(*args) = raise("not to be called")
p Socket.const_get(:APP_NAME), Socket.const_get(:AF_INET) == Socket::AF_INET
