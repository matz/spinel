# spinel: ipv6
# A host with an address of each family, connected to from a local address of
# one: the other family's is passed over, so a refusal is told as one, and
# not as a bind(2) that could not have worked. With one family only, bind(2)
# tells what is wrong.
require "socket"

s = TCPServer.new("127.0.0.1", 0)
closed = s.addr[1]
s.close
def why(host, port, local)
  TCPSocket.new(host, port, local, 0, fast_fallback: false)
rescue SystemCallError => e
  e.message[/\w+\(2\)/]
end

# (a machine may give localhost one address, which leaves nothing to pass over)
both = Addrinfo.getaddrinfo("localhost", closed, nil, :STREAM).map(&:afamily).uniq.size == 2
["127.0.0.1", "::1"].each do |local|
  puts "from #{local}: #{both ? why("localhost", closed, local) : "connect(2)"}"
end
puts "IPv4 from IPv6: #{why("127.0.0.1", closed, "::1")}"
puts "IPv6 from IPv4: #{why("::1", closed, "127.0.0.1")}"
