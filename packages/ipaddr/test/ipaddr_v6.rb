# spinel: int64
# An IPv6 address past 2**64 is a 128-bit integer, which the default
# --int-overflow mode holds too: parsing, prefixes, arithmetic and what
# each address reads back as.
require "ipaddr"

def t
  yield
rescue => e
  "#{e.class}: #{e.message}"
end

%w[2001:db8::1 2001:db8::1/32 2001:db8::1/0 2001:db8::1/128 ::1 ::/96 fe80::1%eth0 [::1] fc00::1 ::ffff:10.0.0.1 ::1.2.3.4 ffff:ffff:ffff:ffff:ffff:ffff:ffff:ffff 1::2::3 2001:db8::1/129].each do |s|
  p [s, t { IPAddr.new(s).to_s }, t { IPAddr.new(s).to_i }, t { IPAddr.new(s).prefix }, t { IPAddr.new(s).inspect }]
  p [t { IPAddr.new(s).private? }, t { IPAddr.new(s).loopback? }, t { IPAddr.new(s).link_local? }, t { IPAddr.new(s).hton.bytes }]
end
a = IPAddr.new("2001:db8::1")
p((a | 15).to_s, (a & 0xffff).to_s, (~IPAddr.new("::")).to_s, (a << 16).to_s, (a >> 16).to_s, (a + 1).to_s, (a - 1).to_s, a.succ.to_s)
p t { (IPAddr.new("::1") << 64).to_s }, t { (IPAddr.new("::1") << 127).to_s }, t { (IPAddr.new("::ffff:ffff:ffff:ffff") + 1).to_s }
p t { (IPAddr.new("::2") << -1).to_s }, t { (IPAddr.new("10.0.0.2") << -1).to_s }, t { (IPAddr.new("10.0.0.2") << -97).to_s }, t { (IPAddr.new("::2") >> 1).to_s }
p t { (IPAddr.new("10.0.0.1") << 8).to_s }, t { (IPAddr.new("10.0.0.1") << 40).to_s }, t { (IPAddr.new("10.0.0.1") << 0).to_s }
p IPAddr.new("2001:db8::/32").include?("2001:db8::5"), IPAddr.new("2001:db8::/32").include?("2001:db9::5"), IPAddr.new("::/0").include?(a)
p a.mask(64).to_range.include?(IPAddr.new("2001:db8::ff")), a.mask(64).to_range.last.to_s, a.mask("ffff::").to_s
p a.netmask, a.mask(48).netmask, a.mask(48).wildcard_mask, a.cidr, a.to_string, a.reverse, a.ip6_arpa
p a <=> IPAddr.new("2001:db8::2"), a == "2001:db8::1", a.eql?(IPAddr.new("2001:db8::1")), { a => 1 }[IPAddr.new("2001:db8::1")]
p [IPAddr.new("2001:db8::2"), IPAddr.new("::1"), a].sort.map(&:to_s)
p IPAddr.new_ntoh(a.hton).to_s, IPAddr.ntop(a.hton), IPAddr.new(a.to_i, Socket::AF_INET6).to_s
p IPAddr.new("::ffff:1.2.3.4").native.to_s, IPAddr.new("1.2.3.4").ipv4_mapped.to_s, IPAddr.new("10.1.2.3/12").to_s, IPAddr.new("10.1.2.3").mask("255.255.0.0").to_s
