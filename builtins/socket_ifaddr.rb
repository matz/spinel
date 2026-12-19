# Socket.getifaddrs and Socket::Ifaddr, spliced by the parser for a program
# that calls Socket.getifaddrs. Each Ifaddr is one entry getifaddrs(3)
# reports, as CRuby's: the interface's name, index and flags, and its
# address, netmask, broadcast and destination address (an Addrinfo each, or
# nil). The runtime reads the entries (Socket.__sp_ifaddr_rows); an address
# of a family with no IP (Linux's AF_PACKET, the BSDs' AF_LINK) is an
# Addrinfo that shows and packs as CRuby does. CRuby's Ifaddr has no
# allocator, so `Socket::Ifaddr.new` raises its TypeError. The entry is kept
# in an ivar of the compiler's own (`@__sp_`), which no reflection sees.
class Socket
  class Ifaddr
    # (Socket.getifaddrs makes each with the key: any other `new` is CRuby's
    # TypeError, as its Ifaddr has no allocator)
    def initialize(row = nil, key = nil)
      raise TypeError, "allocator undefined for Socket::Ifaddr" unless key == :__sp_ifaddr
      @__sp_row = row
    end

    def name = @__sp_row[0]
    def flags = @__sp_row[2]
    def addr = @__sp_row[3]
    def netmask = @__sp_row[4]
    def broadaddr = @__sp_row[5]
    def dstaddr = @__sp_row[6]

    # (if_nametoindex(3) of the name, which knows no interface of it: CRuby's ArgumentError)
    def ifindex
      raise ArgumentError, "invalid interface name: #{name}" if @__sp_row[1] == 0
      @__sp_row[1]
    end

    def inspect
      s = +"#<Socket::Ifaddr #{name}#{@__sp_row[7]}"
      s << " " << addr.inspect_sockaddr if addr
      s << " netmask=" << netmask.inspect_sockaddr if netmask
      s << " broadcast=" << broadaddr.inspect_sockaddr if broadaddr
      s << " dstaddr=" << dstaddr.inspect_sockaddr if dstaddr
      s << ">"
    end
  end

  def self.getifaddrs = Socket.__sp_ifaddr_rows.map { |r| Ifaddr.new(r, :__sp_ifaddr) }
end
