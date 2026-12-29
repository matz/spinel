# The host in the sender row of UDPSocket#recvfrom and #recvfrom_nonblock: the
# name the address reverse-resolves to where the receiving socket's
# do_not_reverse_lookup is false, and else the address.
require "socket"

def pair(host)
  server = UDPSocket.new
  server.bind(host, 0)
  client = UDPSocket.new
  client.bind(host, 0)
  client.connect(host, server.addr[1])
  [server, client]
end

server, client = pair("127.0.0.1")
name = Socket.getaddrinfo("127.0.0.1", nil, nil, :DGRAM, nil, nil, true)[0][2]
port = client.addr[1]

client.send("a", 0)
p server.recvfrom(1) == ["a", ["AF_INET", port, "127.0.0.1", "127.0.0.1"]]

server.do_not_reverse_lookup = false
client.send("b", 0)
row = server.recvfrom(1)[1]
p row == ["AF_INET", port, name, "127.0.0.1"]
p row[2].frozen?
row[2] << "!" unless name == "127.0.0.1"   # (the address's own String where it has no name)
p row[3]
client.send("cd", 0)
p server.recvfrom(1, Socket::MSG_PEEK)[1][2] == name
IO.select([server], nil, nil, 5)
p server.recvfrom_nonblock(2) == ["cd", ["AF_INET", port, name, "127.0.0.1"]]

server.do_not_reverse_lookup = true
client.send("e", 0)
p server.recvfrom(1)[1][2]

# a socket takes the class's default when it is made; the sender's own does
# not matter
BasicSocket.do_not_reverse_lookup = false
client.send("f", 0)
p server.recvfrom(1)[1][2]
named, sender = pair("127.0.0.1")
BasicSocket.do_not_reverse_lookup = true
sender.do_not_reverse_lookup = true
sender.send("g", 0)
p named.recvfrom(1)[1][2] == name

# many rows, each with its own name
rows = 200.times.map do |i|
  sender.send(i.to_s, 0)
  named.recvfrom(8)
end
p rows.each_with_index.all? { |(text, from), i| text == i.to_s && from[2] == name && from[3] == "127.0.0.1" }

[server, client, named, sender].each(&:close)
