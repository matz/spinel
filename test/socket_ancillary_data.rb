# spinel: int64
# spinel: linux -- IP_PKTINFO control messages, which only Linux builds and decodes here
# Socket::AncillaryData: its constructors, readers, #inspect and errors
require "socket"
A = Socket::AncillaryData
a = A.new(:INET, :TCP, :NODELAY, "")
p a, a.family, a.level, a.type, a.data
p A.new("UNIX", "SOCKET", "RIGHTS", "ab"), A.new(:INET6, :IPV6, :PKTINFO, "x\0")
p A.int(:UNIX, :SOCKET, :RIGHTS, 3), A.int(:UNIX, :SOCKET, :RIGHTS, 3).int
u = A.unix_rights(STDOUT, STDERR)
p u, u.data, u.unix_rights == [STDOUT, STDERR], A.new(:UNIX, :SOCKET, :RIGHTS, "").unix_rights
i = A.ip_pktinfo(Addrinfo.tcp("127.0.0.1", 80), 1, Addrinfo.ip("127.0.0.5"))
p i, i.ip_pktinfo, i.data.bytesize
v = A.ipv6_pktinfo(Addrinfo.ip("::1"), 9999)
p v, v.ipv6_pktinfo, v.ipv6_pktinfo_addr, v.ipv6_pktinfo_ifindex
t = A.new(:INET, :SOCKET, :TIMESTAMP, [1, 500].pack("q*"))
p t.timestamp.to_i, t.timestamp.nsec
puts t.inspect.sub(/\d+-\d+-\d+ \d+:\d+:\d+/, "T")
p a.cmsg_is?(:TCP, :NODELAY), a.cmsg_is?(:SOCKET, :RIGHTS)
p A.new(:INET, 250, 7, "z"), A.new(:UNIX, 5, 7, "z"), A.new(99, 1, 77, "z")
def t; yield; rescue => e; puts "#{e.class}: #{e.message}"; end
t { A.new(:INET, :SOCKET, :MOO, "") }
t { A.new(:UNIX, :IP, :TTL, "") }
t { A.new(:INET, :IGMP, "1", "") }
t { A.new(:INET, :IP, :MOO, "") }
t { A.new(:MOO, :IP, :TTL, "") }
["INET\0x", :"UNIX\0"].each { |f| t { A.new(f, :SOCKET, :RIGHTS, "") } }
t { A.new(:INET, :IP, :TTL, 3) }
t { a.int }
t { a.timestamp }
t { a.ip_pktinfo }
t { a.ipv6_pktinfo }
t { a.unix_rights }
t { A.unix_rights(10) }
t { A.ip_pktinfo(Addrinfo.ip("::1"), 1) }
t { a.cmsg_is?(:IPV6, :RIGHTS) }
p a.instance_variables, A.name, a.is_a?(A), a.class
[2**32, 2**32 - 1, -1, -(2**31) - 1].each do |n|
  t { p A.ip_pktinfo(Addrinfo.ip("127.0.0.1"), n).data.unpack1("L") }
  t { p A.ipv6_pktinfo(Addrinfo.ip("::1"), n).ipv6_pktinfo_ifindex }
end
