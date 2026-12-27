# spinel: int64
# An IPAddr is a Hash key, and eql? to another of the same network. Its hash
# is an Integer of the default mode's range.
require "ipaddr"
net = IPAddr.new("192.168.2.0/24")
same = IPAddr.new("192.168.2.0/24")
host = IPAddr.new("192.168.2.0")
p net.hash == same.hash
p net.hash == host.hash
p net.eql?(same), net.eql?(host), net.eql?("192.168.2.0")
seen = { net => "lan" }
p seen[same], seen[host]
seen[host] = "host"
p seen.size
p %w[10.0.0.1 10.0.0.2 10.0.0.1].map { |s| IPAddr.new(s) }.uniq.map(&:to_s)
p IPAddr.new("0.0.0.1", Socket::AF_INET).eql?(IPAddr.new("::1"))
p IPAddr.new("::1").eql?(IPAddr.new("::1"))
