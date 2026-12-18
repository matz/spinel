# Socket::Option is the runtime's option value when the program has an
# Option class of its own elsewhere
require 'socket'
class Option
  def self.int(*) = :own
end
p Option.int(1)
o = Socket::Option.int(:INET, :SOCKET, :KEEPALIVE, 1)
p o, o.int
