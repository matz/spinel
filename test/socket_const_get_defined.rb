require "socket"
# a program's own const_get or const_defined? on Socket, made without `def`, is the one called
class Other
  define_singleton_method(:const_get) { |name| :other }
end
p Other.const_get(:AF_INET)
Socket.define_singleton_method(:const_get) { |name| [:custom, name] }
p Socket.const_get(:AF_INET)
p Socket.const_get(:NO_SUCH)
