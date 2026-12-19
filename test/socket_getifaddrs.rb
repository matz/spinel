# Socket.getifaddrs: an Array of Socket::Ifaddr, one per entry getifaddrs(3)
# reports, each with its name, index, flags and addresses. The output is the
# same on any host: what is checked is the shape, the loopback entry, and
# how inspect is put together from the parts.
require "socket"

list = Socket.getifaddrs
p list.class, list.empty?
p list.all? { |i| i.instance_of?(Socket::Ifaddr) }
p list.all? { |i| i.name.is_a?(String) && i.ifindex.is_a?(Integer) && i.flags.is_a?(Integer) }
addrs = list.flat_map { |i| [i.addr, i.netmask, i.broadaddr, i.dstaddr] }.compact
p addrs.all? { |a| a.is_a?(Addrinfo) && a.afamily != Socket::AF_UNSPEC }

lo = list.find { |i| i.addr && i.addr.ipv4? && i.addr.ip_address == "127.0.0.1" }
p lo.flags & Socket::IFF_LOOPBACK != 0, lo.flags & Socket::IFF_UP != 0
p lo.netmask.ip_address
p lo.inspect.start_with?("#<Socket::Ifaddr #{lo.name} UP,LOOPBACK,")
p lo.inspect.end_with?(" 127.0.0.1 netmask=255.0.0.0>")
p list.select { |i| i.name == lo.name }.map(&:ifindex).uniq.size

list.each do |i|
  parts = []
  parts << " #{i.addr.inspect_sockaddr}" if i.addr
  parts << " netmask=#{i.netmask.inspect_sockaddr}" if i.netmask
  parts << " broadcast=#{i.broadaddr.inspect_sockaddr}" if i.broadaddr
  parts << " dstaddr=#{i.dstaddr.inspect_sockaddr}" if i.dstaddr
  raise "inspect: #{i.inspect}" unless i.inspect.start_with?("#<Socket::Ifaddr #{i.name} ") && i.inspect.end_with?("#{parts.join}>")
end
p :inspect_ok

# an address of no IP family (Linux's AF_PACKET) answers as CRuby's Addrinfo does
raw = addrs.find { |a| !a.ip? && !a.unix? }
if raw
  p raw.inspect == "#<Addrinfo: #{raw.inspect_sockaddr}>", raw.to_sockaddr.bytesize > 0
  p((raw.ip_address rescue $!.class), (raw.ip_port rescue $!.message))
else
  p true, true
  p SocketError, "need IPv4 or IPv6 address"
end

u = Addrinfo.unix("/tmp/sock")
p((u.ip_address rescue $!.message), (lo.addr.unix_path rescue $!.message))
p((Socket::Ifaddr.new rescue $!))

# the class's surface is CRuby's: its readers and inspect, no constants
p Socket::Ifaddr.instance_methods(false).sort
p Socket::Ifaddr.constants, Socket::Ifaddr.superclass
p lo.respond_to?(:initialize), lo.respond_to?(:ifindex), lo.public_methods(false).sort == Socket::Ifaddr.instance_methods(false).sort
p lo.instance_variables
