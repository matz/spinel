# a const_get of the program's own on Socket answers, and one of another class leaves Socket's alone
require "socket"
class Options
  def const_get(n) = "option #{n}"
end
p Options.new.const_get(:AF_INET), Socket.const_get(:AF_INET) == Socket::AF_INET
