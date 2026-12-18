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
    attr_reader :name, :flags, :addr, :netmask, :broadaddr, :dstaddr

    # (Socket.getifaddrs makes each with the key: any other `new` is CRuby's
    # TypeError, as its Ifaddr has no allocator)
    def initialize(row = nil, key = nil)
      raise TypeError, "allocator undefined for Socket::Ifaddr" unless key == :__sp_ifaddr
      @name, @ifindex, @flags, @addr, @netmask, @broadaddr, @dstaddr, @flag_text = row
    end

    # (if_nametoindex(3) of the name, which knows no interface of it: CRuby's ArgumentError)
    def ifindex
      raise ArgumentError, "invalid interface name: #{@name}" if @ifindex == 0
      @ifindex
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

  def self.getifaddrs = Socket.__sp_ifaddr_rows.map { |r| Ifaddr.new(r, :__sp_ifaddr) }
end
