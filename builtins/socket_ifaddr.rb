# Socket.getifaddrs and Socket::Ifaddr, spliced by the parser for a program
# that calls Socket.getifaddrs. Each Ifaddr is one entry getifaddrs(3)
# reports, as CRuby's: the interface's name, index and flags, and its
# address, netmask, broadcast and destination address (an Addrinfo each, or
# nil). The runtime reads the entries (Socket.__sp_ifaddr_rows); an address
# of a family with no IP (Linux's AF_PACKET, the BSDs' AF_LINK) is an
# Addrinfo that shows and packs as CRuby's does. CRuby's Ifaddr has no
# allocator, so `Socket::Ifaddr.new` raises its TypeError.
class Socket
  class Ifaddr
    attr_reader :name, :ifindex, :flags, :addr, :netmask, :broadaddr, :dstaddr

    # (the key Socket.getifaddrs makes each with: any other `new` is
    # CRuby's TypeError, as its Ifaddr has no allocator)
    SP_KEY = Object.new

    def initialize(row = nil, key = nil)
      raise TypeError, "allocator undefined for Socket::Ifaddr" unless key.equal?(SP_KEY)
      @name, @ifindex, @flags, @addr, @netmask, @broadaddr, @dstaddr, @flag_text = row
    end

    def inspect
      s = +"#<Socket::Ifaddr #{@name}#{@flag_text}"
      s << " " << @addr.inspect_sockaddr if @addr
      s << " netmask=" << @netmask.inspect_sockaddr if @netmask
      s << " broadcast=" << @broadaddr.inspect_sockaddr if @broadaddr
      s << " dstaddr=" << @dstaddr.inspect_sockaddr if @dstaddr
      s << ">"
    end
  end

  def self.getifaddrs = Socket.__sp_ifaddr_rows.map { |r| Ifaddr.new(r, Ifaddr::SP_KEY) }
end
