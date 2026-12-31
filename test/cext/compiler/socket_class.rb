require "socket"
require_relative "socket_class"

p SocketClass.klass
p SocketClass.klass.equal?(Socket)
p SocketClass.klass < BasicSocket
