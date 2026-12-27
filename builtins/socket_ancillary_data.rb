# Socket::AncillaryData, spliced by the parser for a program that names it, or
# calls #recvmsg, which answers one per control message received, or #sendmsg,
# which takes one or an object like it (and their _nonblock forms). The runtime reads and packs what the C structures and the constant
# names decide (Socket.__sp_cmsg, by the operation its first argument names);
# it makes an AncillaryData of a received message, and asks one passed to
# #sendmsg for its parts, through the lambda below. The state is kept in ivars
# of the compiler's own (`@__sp_`), which no reflection sees.
class Socket
  class AncillaryData
    def initialize(family, level, type, data)
      @__sp_parts = Socket.__sp_cmsg(["new", family, level, type, data])
      @__sp_ios = nil
    end

    def self.int(family, level, type, integer)
      new(family, level, type, Socket.__sp_cmsg(["pack_int", integer]))
    end

    def self.unix_rights(*ios)
      ios.each { |io| raise TypeError, "IO expected" unless io.is_a?(IO) }
      a = new(Socket::AF_UNIX, Socket::SOL_SOCKET, Socket::SCM_RIGHTS, ios.map { |io| io.fileno }.pack("i*"))
      a.__sp_ios = ios.freeze
      a
    end

    def self.ip_pktinfo(addr, ifindex, spec_dst = nil)
      data = Socket.__sp_cmsg(["pack_ip", addr, ifindex, spec_dst])   # (first: IP_PKTINFO may not exist where this raises)
      new(Socket::AF_INET, Socket::IPPROTO_IP, Socket::IP_PKTINFO, data)
    end

    def self.ipv6_pktinfo(addr, ifindex)
      data = Socket.__sp_cmsg(["pack_ipv6", addr, ifindex])
      new(Socket::AF_INET6, Socket::IPPROTO_IPV6, Socket::IPV6_PKTINFO, data)
    end

    def family = @__sp_parts[0]
    def level = @__sp_parts[1]
    def type = @__sp_parts[2]
    def data = @__sp_parts[3]

    def int = Socket.__sp_cmsg(["int", data])
    def ip_pktinfo = Socket.__sp_cmsg(["ip", level, type, data])
    def ipv6_pktinfo = Socket.__sp_cmsg(["ipv6", level, type, data])
    def ipv6_pktinfo_addr = ipv6_pktinfo[0]
    def ipv6_pktinfo_ifindex = ipv6_pktinfo[1]

    def timestamp
      t = Socket.__sp_cmsg(["time", level, type, data])
      Time.at(t[0], t[1], :nsec)
    end

    def unix_rights
      unless level == Socket::SOL_SOCKET && type == Socket::SCM_RIGHTS
        raise TypeError, "SCM_RIGHTS ancillary data expected"
      end
      @__sp_ios
    end

    def cmsg_is?(level, type)
      ids = Socket.__sp_cmsg(["ids", family, level, type])
      ids[1] == self.level && ids[2] == self.type
    end

    def inspect = "#<#{self.class}:#{Socket.__sp_cmsg(["inspect", family, level, type, data])}>"

    def __sp_ios=(ios)
      @__sp_ios = ios
    end

    @__sp_hook = lambda do |q|
      q[0] == "recv" ? Socket.__sp_ancdata(q[1]) : [q[1].level, q[1].type, q[1].data]
    end
    Socket.__sp_cmsg(["hook", @__sp_hook])
  end

  # a received message's [family, level, type, data, IOs or nil]
  def self.__sp_ancdata(row)
    a = AncillaryData.new(row[0], row[1], row[2], row[3])
    a.__sp_ios = row[4].freeze if row[4]
    a
  end
end
