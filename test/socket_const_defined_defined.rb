require "socket"
# Socket.const_get does not ask a const_defined? that the program defines
AA_B = 1
Socket.define_singleton_method(:const_defined?) { |name, inherit = true| puts "asked"; true }
p Socket.const_get(:AA_B)
p Socket.const_get(:AF_INET) == Socket::AF_INET
