module Packet
  class << self
    attr_accessor :length
  end
end
Packet.length = 1180591620717411303424
["foo", Packet].each { |v| p Integer(v.length) }
